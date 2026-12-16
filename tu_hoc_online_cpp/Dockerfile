FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ cmake make git ca-certificates libsqlite3-dev libssl-dev libcpp-httplib-dev && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY . .
RUN g++ -std=c++17 -O2 server.cpp -o /tu-hoc-online -lcpp-httplib -lsqlite3 -lssl -lcrypto -pthread

FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends libsqlite3-0 libssl3 libcpp-httplib0.11 && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY --from=build /tu-hoc-online /app/tu-hoc-online
COPY public /app/public
RUN mkdir -p /var/data
ENV PORT=10000
ENV DB_PATH=/var/data/tu_hoc.db
EXPOSE 10000
CMD ["/app/tu-hoc-online"]
