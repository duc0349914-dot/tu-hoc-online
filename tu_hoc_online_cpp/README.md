# Tự Học Online - C++ starter project

## Tính năng
- Giao diện responsive cho học sinh.
- Danh sách môn học và bài học mẫu.
- Đăng ký / đăng nhập, mật khẩu được băm bằng PBKDF2-HMAC-SHA256.
- Session cookie HttpOnly, Secure, SameSite=Lax.
- Lưu tiến độ bài học bằng SQLite.
- Bài trắc nghiệm mẫu, chấm điểm phía máy chủ.

## Cấu trúc
```
tu_hoc_online_cpp/
├── server.cpp
├── Dockerfile
├── render.yaml
├── README.md
└── public/
    └── index.html
```

## Chạy local trên Windows
Cách dễ nhất là dùng Docker Desktop:
1. Cài Docker Desktop.
2. Mở PowerShell tại thư mục dự án.
3. Chạy:
   `docker build -t tu-hoc-online .`
4. Chạy:
   `docker run --rm -p 8080:10000 -e PORT=10000 -e DB_PATH=/tmp/tu_hoc.db tu-hoc-online`
5. Mở `http://localhost:8080`.

Nếu muốn biên dịch trực tiếp bằng MinGW, bạn cần cài và liên kết đúng các thư viện cpp-httplib, SQLite3 và OpenSSL. Dùng Docker sẽ đơn giản hơn và giống môi trường triển khai.

## Đưa website lên Internet bằng Render
1. Tạo tài khoản GitHub và Render (có thể cần người lớn hỗ trợ phần tài khoản/thanh toán).
2. Tạo repository GitHub mới, tải toàn bộ các file trong thư mục dự án lên.
3. Trên Render chọn **New → Web Service**, kết nối repository.
4. Chọn runtime **Docker** để Render dùng Dockerfile trong dự án.
5. Đặt tên dịch vụ, chọn khu vực gần người dùng.
6. Thiết lập health check path là `/health`.
7. Để dữ liệu tài khoản/tiến độ không bị mất sau khi khởi động lại, cần gắn Persistent Disk tại `/var/data` và giữ `DB_PATH=/var/data/tu_hoc.db`. Persistent Disk chỉ dùng được với dịch vụ trả phí theo tài liệu Render hiện hành.
8. Nhấn Deploy. Khi triển khai thành công, Render cấp URL dạng `https://ten-dich-vu.onrender.com`.

Lưu ý: Render Free có thể ngủ khi không hoạt động và hệ thống tệp mặc định là tạm thời. Không dùng SQLite trên ổ đĩa tạm nếu cần giữ tài khoản/tiến độ lâu dài. Đọc tài liệu Render trước khi chọn gói và chi phí.

## Trước khi dùng thật
Đây là bản khởi đầu học tập, chưa phải hệ thống trường học hoàn chỉnh:
- Câu hỏi, nội dung bài học đang là dữ liệu minh họa.
- Chưa có trang quản trị giáo viên, tải video/tài liệu, xác minh email, quên mật khẩu, chống spam/rate limit, CSRF token, sao lưu tự động hoặc phân quyền.
- Chưa nên thu thập thông tin nhạy cảm của học sinh. Nếu triển khai cho học sinh thật, hãy nhờ người lớn/nhà trường xem xét quyền riêng tư, bảo mật và quy định áp dụng.
- Cần bổ sung kiểm thử bảo mật, giới hạn đăng nhập, email verification, backup và chính sách quyền riêng tư trước khi mở rộng.
