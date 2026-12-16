#include "httplib.h"
#include <sqlite3.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>
#include <iostream>
#include <string>
#include <vector>
#include <mutex>
#include <cstdlib>
#include <ctime>
#include <cstdio>

sqlite3* db = nullptr;
std::mutex db_mutex;

std::string env(const char* key, const char* fallback) {
    const char* v = std::getenv(key);
    return v ? v : fallback;
}
std::string escape_json(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == '"') o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else if (c < 32) { char b[7]; std::snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
        else o += static_cast<char>(c);
    }
    return o;
}
void send_json(httplib::Response& res, const std::string& body, int status=200) {
    res.status = status;
    res.set_content(body, "application/json; charset=utf-8");
}
bool sql(const char* statement) {
    char* err = nullptr;
    int rc = sqlite3_exec(db, statement, nullptr, nullptr, &err);
    if (err) { std::cerr << err << "\n"; sqlite3_free(err); }
    return rc == SQLITE_OK;
}
std::string random_hex(int bytes) {
    std::vector<unsigned char> data(bytes);
    if (RAND_bytes(data.data(), static_cast<int>(data.size())) != 1) return "";
    const char* hex = "0123456789abcdef";
    std::string out;
    for (unsigned char c : data) { out += hex[c >> 4]; out += hex[c & 15]; }
    return out;
}
std::string password_hash(const std::string& password, const std::string& salt) {
    unsigned char output[32];
    if (PKCS5_PBKDF2_HMAC(password.c_str(), static_cast<int>(password.size()),
        reinterpret_cast<const unsigned char*>(salt.data()), static_cast<int>(salt.size()),
        210000, EVP_sha256(), sizeof(output), output) != 1) return "";
    const char* hex = "0123456789abcdef";
    std::string out;
    for (unsigned char c : output) { out += hex[c >> 4]; out += hex[c & 15]; }
    OPENSSL_cleanse(output, sizeof(output));
    return out;
}
void init_database() {
    std::string path = env("DB_PATH", "data/tu_hoc.db");
    sqlite3* opened = nullptr;
    if (sqlite3_open(path.c_str(), &opened) != SQLITE_OK) {
        std::string msg = opened ? sqlite3_errmsg(opened) : "SQLite open error";
        if (opened) sqlite3_close(opened);
        throw std::runtime_error(msg);
    }
    db = opened;
    sql("PRAGMA journal_mode=WAL;");
    sql("PRAGMA foreign_keys=ON;");
    sql("CREATE TABLE IF NOT EXISTS users(id INTEGER PRIMARY KEY AUTOINCREMENT,name TEXT NOT NULL,email TEXT NOT NULL UNIQUE,salt TEXT NOT NULL,password_hash TEXT NOT NULL,created_at TEXT DEFAULT CURRENT_TIMESTAMP);");
    sql("CREATE TABLE IF NOT EXISTS sessions(token TEXT PRIMARY KEY,user_id INTEGER NOT NULL,expires_at INTEGER NOT NULL,FOREIGN KEY(user_id) REFERENCES users(id) ON DELETE CASCADE);");
    sql("CREATE TABLE IF NOT EXISTS progress(user_id INTEGER NOT NULL,lesson_id INTEGER NOT NULL,done INTEGER NOT NULL DEFAULT 1,PRIMARY KEY(user_id,lesson_id),FOREIGN KEY(user_id) REFERENCES users(id) ON DELETE CASCADE);");
}
std::string get_cookie(const httplib::Request& req) {
    std::string cookies = req.get_header_value("Cookie");
    std::string key = "study_session=";
    size_t p = cookies.find(key);
    if (p == std::string::npos) return "";
    p += key.size();
    size_t e = cookies.find(';', p);
    return cookies.substr(p, e == std::string::npos ? std::string::npos : e-p);
}
int user_id_from_request(const httplib::Request& req) {
    std::string token = get_cookie(req);
    if (token.empty()) return 0;
    sqlite3_stmt* st = nullptr;
    sqlite3_prepare_v2(db, "SELECT user_id FROM sessions WHERE token=? AND expires_at>?", -1, &st, nullptr);
    sqlite3_bind_text(st, 1, token.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 2, static_cast<sqlite3_int64>(std::time(nullptr)));
    int id = sqlite3_step(st) == SQLITE_ROW ? sqlite3_column_int(st, 0) : 0;
    sqlite3_finalize(st);
    return id;
}
bool find_user(const std::string& email, int& id, std::string& salt, std::string& hash, std::string* name=nullptr) {
    sqlite3_stmt* st = nullptr;
    sqlite3_prepare_v2(db, "SELECT id,salt,password_hash,name FROM users WHERE email=?", -1, &st, nullptr);
    sqlite3_bind_text(st, 1, email.c_str(), -1, SQLITE_TRANSIENT);
    bool found = sqlite3_step(st) == SQLITE_ROW;
    if (found) {
        id = sqlite3_column_int(st, 0);
        salt = reinterpret_cast<const char*>(sqlite3_column_text(st, 1));
        hash = reinterpret_cast<const char*>(sqlite3_column_text(st, 2));
        if (name) *name = reinterpret_cast<const char*>(sqlite3_column_text(st, 3));
    }
    sqlite3_finalize(st);
    return found;
}

const char* COURSE_JSON = R"JSON([
 {"id":1,"name":"Toán học","icon":"📐","description":"Ôn tập kiến thức, công thức và luyện giải bài tập.","lessons":[{"id":101,"title":"Hàm số lượng giác","description":"Ôn tập khái niệm, tập xác định và tính chất cơ bản."},{"id":102,"title":"Dãy số","description":"Tìm hiểu dãy số và các dạng bài tập cơ bản."},{"id":103,"title":"Giới hạn","description":"Làm quen với khái niệm giới hạn và quy tắc tính."}]},
 {"id":2,"name":"Ngữ văn","icon":"📖","description":"Đọc hiểu văn bản và rèn kỹ năng viết bài.","lessons":[{"id":201,"title":"Đọc hiểu văn bản","description":"Xác định nội dung, chủ đề và thông điệp."},{"id":202,"title":"Nghị luận xã hội","description":"Xây dựng luận điểm, lý lẽ và dẫn chứng."}]},
 {"id":3,"name":"Tiếng Anh","icon":"🌍","description":"Từ vựng, ngữ pháp và kỹ năng đọc hiểu.","lessons":[{"id":301,"title":"Thì hiện tại hoàn thành","description":"Cấu trúc, cách dùng và dấu hiệu nhận biết."},{"id":302,"title":"Câu bị động","description":"Cách chuyển câu chủ động sang câu bị động."}]},
 {"id":4,"name":"Vật lý","icon":"⚛️","description":"Lý thuyết, công thức và bài tập vận dụng.","lessons":[{"id":401,"title":"Dao động điều hòa","description":"Các đại lượng và phương trình dao động."},{"id":402,"title":"Sóng cơ","description":"Khái niệm sóng cơ và các đại lượng đặc trưng."}]}
])JSON";

int main() {
    try { init_database(); }
    catch (const std::exception& e) { std::cerr << "Database error: " << e.what() << "\n"; return 1; }

    httplib::Server app;
    app.set_payload_max_length(1024 * 1024);
    app.set_default_headers({
        {"X-Content-Type-Options", "nosniff"},
        {"X-Frame-Options", "DENY"},
        {"Referrer-Policy", "strict-origin-when-cross-origin"}
    });

    app.Get("/", [](const httplib::Request&, httplib::Response& res) {
        res.set_file_content("public/index.html", "text/html; charset=utf-8");
    });
    app.Get("/health", [](const httplib::Request&, httplib::Response& res) {
        send_json(res, "{\"ok\":true}");
    });
    app.Get("/api/courses", [](const httplib::Request&, httplib::Response& res) {
        send_json(res, COURSE_JSON);
    });
    app.Get("/api/me", [](const httplib::Request& req, httplib::Response& res) {
        int uid = user_id_from_request(req);
        if (!uid) { send_json(res, "{\"loggedIn\":false}"); return; }
        sqlite3_stmt* st = nullptr;
        sqlite3_prepare_v2(db, "SELECT name,email FROM users WHERE id=?", -1, &st, nullptr);
        sqlite3_bind_int(st, 1, uid);
        std::string name, email;
        if (sqlite3_step(st) == SQLITE_ROW) {
            name = reinterpret_cast<const char*>(sqlite3_column_text(st, 0));
            email = reinterpret_cast<const char*>(sqlite3_column_text(st, 1));
        }
        sqlite3_finalize(st);
        send_json(res, "{\"loggedIn\":true,\"name\":\"" + escape_json(name) + "\",\"email\":\"" + escape_json(email) + "\"}");
    });
    app.Post("/api/register", [](const httplib::Request& req, httplib::Response& res) {
        if (!req.has_param("name") || !req.has_param("email") || !req.has_param("password")) {
            send_json(res, "{\"error\":\"Vui long dien day du thong tin.\"}", 400); return;
        }
        std::string name=req.get_param_value("name"), email=req.get_param_value("email"), pw=req.get_param_value("password");
        if (name.size()<2 || name.size()>80 || email.size()>180 || email.find('@')==std::string::npos || pw.size()<10 || pw.size()>200) {
            send_json(res, "{\"error\":\"Ten/email khong hop le hoac mat khau phai co it nhat 10 ky tu.\"}", 400); return;
        }
        std::lock_guard<std::mutex> lock(db_mutex);
        std::string salt=random_hex(16), hash=password_hash(pw,salt);
        sqlite3_stmt* st=nullptr;
        sqlite3_prepare_v2(db,"INSERT INTO users(name,email,salt,password_hash) VALUES(?,?,?,?)",-1,&st,nullptr);
        sqlite3_bind_text(st,1,name.c_str(),-1,SQLITE_TRANSIENT);
        sqlite3_bind_text(st,2,email.c_str(),-1,SQLITE_TRANSIENT);
        sqlite3_bind_text(st,3,salt.c_str(),-1,SQLITE_TRANSIENT);
        sqlite3_bind_text(st,4,hash.c_str(),-1,SQLITE_TRANSIENT);
        int rc=sqlite3_step(st); sqlite3_finalize(st);
        if(rc!=SQLITE_DONE){send_json(res,"{\"error\":\"Email da duoc dang ky hoac khong the tao tai khoan.\"}",409);return;}
        send_json(res,"{\"ok\":true,\"message\":\"Dang ky thanh cong. Hay dang nhap.\"}");
    });
    app.Post("/api/login", [](const httplib::Request& req, httplib::Response& res) {
        if(!req.has_param("email")||!req.has_param("password")){send_json(res,"{\"error\":\"Thieu email hoac mat khau.\"}",400);return;}
        std::lock_guard<std::mutex> lock(db_mutex);
        int id=0; std::string salt,hash;
        if(!find_user(req.get_param_value("email"),id,salt,hash) || password_hash(req.get_param_value("password"),salt)!=hash){
            send_json(res,"{\"error\":\"Email hoac mat khau khong dung.\"}",401);return;
        }
        std::string token=random_hex(32);
        sqlite3_stmt* st=nullptr;
        sqlite3_prepare_v2(db,"INSERT INTO sessions(token,user_id,expires_at) VALUES(?,?,?)",-1,&st,nullptr);
        sqlite3_bind_text(st,1,token.c_str(),-1,SQLITE_TRANSIENT);
        sqlite3_bind_int(st,2,id);
        sqlite3_bind_int64(st,3,static_cast<sqlite3_int64>(std::time(nullptr))+60*60*24*14);
        sqlite3_step(st); sqlite3_finalize(st);
        // Render terminates HTTPS at its proxy; Secure cookie is required on public deployment.
        res.set_header("Set-Cookie","study_session="+token+"; Path=/; HttpOnly; Secure; SameSite=Lax; Max-Age=1209600");
        send_json(res,"{\"ok\":true,\"message\":\"Dang nhap thanh cong.\"}");
    });
    app.Post("/api/logout", [](const httplib::Request& req, httplib::Response& res) {
        std::string token=get_cookie(req);
        sqlite3_stmt* st=nullptr;
        sqlite3_prepare_v2(db,"DELETE FROM sessions WHERE token=?",-1,&st,nullptr);
        sqlite3_bind_text(st,1,token.c_str(),-1,SQLITE_TRANSIENT); sqlite3_step(st); sqlite3_finalize(st);
        res.set_header("Set-Cookie","study_session=; Path=/; HttpOnly; Secure; SameSite=Lax; Max-Age=0");
        send_json(res,"{\"ok\":true}");
    });
    app.Get("/api/progress", [](const httplib::Request& req, httplib::Response& res) {
        int uid=user_id_from_request(req);
        if(!uid){send_json(res,"{\"error\":\"Vui long dang nhap.\"}",401);return;}
        sqlite3_stmt* st=nullptr;
        sqlite3_prepare_v2(db,"SELECT lesson_id FROM progress WHERE user_id=? AND done=1",-1,&st,nullptr);
        sqlite3_bind_int(st,1,uid);
        std::string out="{\"completed\":["; bool first=true;
        while(sqlite3_step(st)==SQLITE_ROW){if(!first)out+=",";first=false;out+=std::to_string(sqlite3_column_int(st,0));}
        sqlite3_finalize(st); out+="]}"; send_json(res,out);
    });
    app.Post(R"(/api/progress/(\d+))", [](const httplib::Request& req, httplib::Response& res) {
        int uid=user_id_from_request(req);
        if(!uid){send_json(res,"{\"error\":\"Vui long dang nhap.\"}",401);return;}
        int lesson=std::stoi(req.matches[1]);
        sqlite3_stmt* st=nullptr;
        sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO progress(user_id,lesson_id,done) VALUES(?,?,1)",-1,&st,nullptr);
        sqlite3_bind_int(st,1,uid); sqlite3_bind_int(st,2,lesson); sqlite3_step(st); sqlite3_finalize(st);
        send_json(res,"{\"ok\":true}");
    });
    app.Get("/api/quiz", [](const httplib::Request&, httplib::Response& res) {
        send_json(res,R"JSON([
          {"question":"Giá trị của sin(90°) bằng bao nhiêu?","options":["0","1","-1","1/2"]},
          {"question":"Một giờ có bao nhiêu phút?","options":["30","45","60","100"]},
          {"question":"Đơn vị của tần số trong hệ SI là gì?","options":["Mét","Giây","Héc (Hz)","Niutơn"]}
        ])JSON");
    });
    app.Post("/api/quiz/submit", [](const httplib::Request& req, httplib::Response& res) {
        if(!req.has_param("answers")){send_json(res,"{\"error\":\"Chua co dap an.\"}",400);return;}
        int answers[3]={-1,-1,-1},i=0;
        std::string raw=req.get_param_value("answers"); size_t start=0;
        while(i<3){size_t comma=raw.find(',',start);std::string part=raw.substr(start,comma==std::string::npos?std::string::npos:comma-start);try{answers[i]=std::stoi(part);}catch(...){}++i;if(comma==std::string::npos)break;start=comma+1;}
        const int correct[3]={1,2,2}; int score=0;
        for(int n=0;n<3;n++)if(answers[n]==correct[n])score++;
        send_json(res,"{\"score\":"+std::to_string(score)+",\"total\":3,\"percent\":"+std::to_string(score*100/3)+"}");
    });

    int port=std::stoi(env("PORT","8080"));
    std::cout<<"Tu Hoc Online dang chay tai cong "<<port<<"\n";
    bool ok=app.listen("0.0.0.0",port);
    sqlite3_close(db);
    return ok?0:1;
}
