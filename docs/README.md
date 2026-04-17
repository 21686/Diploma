# Pulse — Corporate Communication Platform

**C++17 / gRPC / Crow** backend + **Vue 3** frontend for a corporate intranet system.

Provides:
- **HTTP API** (Crow, port 50501) — authentication, profiles, messenger, mail, files, boards, calendar
- **gRPC services** — MessengerService (50502), MailService (50503), FileManagerService (50504), BoardService (50505), CalendarService (50506)
- **Vue 3 SPA** (`client/`) — full web interface with Vite dev server
- **Admin panel** — static HTML at `server/admin/index.html` (file server administration)
- **Installer** (`installer/`) — automated setup scripts for Linux and Windows
- **Signal-aware shutdown** with graceful thread management

---

## Quick start

### Prerequisites

- CMake >= 3.21
- C++17 compiler (GCC 14 on Linux)
- vcpkg for dependency management
- PostgreSQL running on `localhost:5432`
- Node.js >= 18 + npm (for the Vue client)

### Build

```bash
cd /path/to/Diploma
cmake -B build -S .
cmake --build build --parallel
```

After a successful build, `build/bin/` will contain:
- **`server`** — main binary (HTTP + all gRPC services)
- Config copies: `db_config.json`, `web_config.json`, `grpc_config.json`
- Admin panel copy: `admin/index.html`
- **Storage directory**: `storage/` with `Общее/` and `Тест/` subfolders; `storage/Тест/test.txt` — test file

### Run

The server binary presents an **interactive control menu** on startup:

```bash
./build/bin/server
```

```
=== Corporate Messenger — Control Panel ===
1. Install  (generate database schema)
2. Start    (web :50501 + messenger :50502 + mail :50503 + files :50504)
3. Shutdown (stop all services)
4. Exit
===========================================
Choose an option (1-4):
```

- **Option 1** — generate the base SQL schema (run once on first deployment)
- **Option 2** — start all services (HTTP + 5 gRPC threads)
- **Option 3** — request graceful shutdown
- **Option 4** — exit the process

```bash
# Start the Vue client (development)
cd client
npm install
npm run dev
# open http://localhost:8000
```

> **Note:** The HTTP port is hardcoded to `50501` in `main.cpp` (`policy::webServerPort`).
> The `port` field in `web_config.json` is currently unused for the HTTP server.

### Database setup

Default credentials from `server/core/configs/db_config.json`:

```json
{ "host": "localhost", "port": 5432, "dbname": "pulse", "user": "pulse", "password": "postgres" }
```

Create the PostgreSQL user and database to match:

```bash
sudo -u postgres psql <<EOF
CREATE USER pulse WITH PASSWORD 'postgres';
CREATE DATABASE pulse ENCODING 'UTF8' TEMPLATE template0;
GRANT ALL PRIVILEGES ON DATABASE pulse TO pulse;
EOF
```

Generate and apply the base schema using the server menu (option 1), then apply additional schemas:

```bash
# File server tables + seed data
psql -h localhost -U pulse -d pulse -f sql/file_server_schema.sql
psql -h localhost -U pulse -d pulse -f sql/file_server_test_data.sql

# Mail tables
psql -h localhost -U pulse -d pulse -f sql/mail_schema.sql

# Calendar tables
psql -h localhost -U pulse -d pulse -f sql/calendar_schema.sql
```

`sql/file_server_schema.sql` truncates existing file-server data and seeds the initial folder structure (`storage`, `Общее`, `Тест`). `sql/file_server_test_data.sql` inserts test files.

---

## Project structure

```
Diploma/
├── CMakeLists.txt                        # Build configuration
├── CMakePresets.json                     # CMake presets
├── vcpkg.json                            # vcpkg manifest
├── docker-compose.yml                    # PostgreSQL + dev setup
├── Dockerfile.server                     # Docker image for the server binary
├── build_installer.sh                    # Script to build the installer archive
│
├── server/
│   ├── core/
│   │   ├── main.cpp                      # Entry point: starts HTTP + gRPC threads
│   │   ├── configs/
│   │   │   ├── db_config.json            # PostgreSQL connection settings
│   │   │   ├── web_config.json           # HTTP port, storage_root
│   │   │   └── grpc_config.json          # gRPC service addresses
│   │   ├── server_on_off/
│   │   │   ├── on_off.hpp                # Signal handlers, shutdown flag
│   │   │   └── on_off.cpp
│   │   └── installation/
│   │       └── sql_generator.cpp         # Base DB schema generation on first run
│   │
│   ├── common/
│   │   └── config_loader.cpp             # JSON config loader utility
│   │
│   ├── admin/
│   │   └── index.html                    # Admin panel (file server management)
│   │
│   └── web_core/
│       ├── web_server/
│       │   ├── web_server.hpp
│       │   └── web_server.cpp            # Crow HTTP server, route registration
│       ├── request_router/
│       │   ├── request_router.hpp
│       │   └── request_router.cpp        # HTTP -> gRPC dispatcher
│       ├── auth_service/
│       │   ├── auth_service.hpp
│       │   └── auth_service.cpp          # Employee authentication via PostgreSQL
│       ├── initialize_service/
│       │   └── web_initialize.cpp        # Web init tasks
│       ├── messenger_service/
│       │   ├── messenger_service.hpp
│       │   └── messenger_service.cpp     # Async gRPC messenger (port 50502)
│       ├── mail_service/
│       │   ├── mail_service.hpp
│       │   ├── mail_service.cpp          # gRPC mail service (port 50503)
│       │   └── external_mail_stub.cpp    # External mail stub
│       ├── file_manager_service/
│       │   ├── file_manager_service.hpp
│       │   └── file_manager_service.cpp  # gRPC file manager (port 50504)
│       ├── board_service/
│       │   ├── board_service.hpp
│       │   └── board_service.cpp         # gRPC board service (port 50505)
│       ├── calendar_service/
│       │   ├── calendar_service.hpp
│       │   └── calendar_service.cpp      # gRPC calendar service (port 50506)
│       └── services/
│           └── profile_service/
│               └── profile_service.cpp   # Employee profile service
│
├── client/
│   ├── src/
│   │   ├── views/
│   │   │   ├── AuthView.vue              # Login page
│   │   │   ├── MainView.vue              # Dashboard with quick links
│   │   │   ├── MessengerView.vue         # Real-time chat
│   │   │   ├── MailView.vue              # Corporate mail client
│   │   │   ├── FileView.vue              # File manager
│   │   │   ├── BoardView.vue             # Kanban task boards
│   │   │   ├── CalendarView.vue          # Event calendar
│   │   │   ├── TelemostView.vue          # Video calls (UI stub)
│   │   │   └── ProfileView.vue           # User profile & settings
│   │   ├── components/
│   │   │   └── AppSidebar.vue            # Navigation sidebar (SVG icons, notifications)
│   │   ├── stores/
│   │   │   └── session.js                # Pinia session store
│   │   ├── router/
│   │   │   └── index.js                  # Routes + auth guard
│   │   └── api.js                        # API_BASE auto-detection
│   ├── package.json
│   └── vite.config.js                    # Port 8000, alias @→src
│
├── sql/
│   ├── file_server_schema.sql            # File server tables + seed folders
│   ├── file_server_test_data.sql         # Test file records
│   ├── mail_schema.sql                   # Mail tables
│   └── calendar_schema.sql              # Calendar tables
│
├── installer/
│   ├── install.py                        # Python setup wizard
│   ├── install_linux.sh                  # Linux installer script
│   └── install_windows.ps1              # Windows installer script
│
├── generated/                            # Auto-generated protobuf/gRPC sources
│   └── messenger/
│       ├── messenger.pb.{cc,h}
│       └── messenger.grpc.pb.{cc,h}
│
├── extern/
│   └── crow/                             # Crow HTTP library (header-only)
│
└── style/
    ├── CODESTYLE(1).md                   # C++ code style guide
    ├── ARCHITECTURE.md                   # Architecture principles
    ├── BUILD.md                          # Build tools reference
    └── GIT.md                            # Git workflow
```

---

## Network ports

| Service                | Port  | Protocol | Purpose                                          |
|------------------------|-------|----------|--------------------------------------------------|
| HTTP API               | 50501 | HTTP     | Crow web server (all REST endpoints + SPA)       |
| MessengerService       | 50502 | gRPC     | Async real-time messenger (CompletionQueue)      |
| MailService            | 50503 | gRPC     | Corporate mail (send/receive/folders)            |
| FileManagerService     | 50504 | gRPC     | File upload/download/listing                     |
| BoardService           | 50505 | gRPC     | Kanban boards, columns, cards                    |
| CalendarService        | 50506 | gRPC     | Events, department calendar, notifications       |
| TelemostService        | 50507 | gRPC     | WebRTC signaling (offer/answer/ICE, in-memory)   |
| PostgreSQL             | 5432  | TCP      | Database                                         |
| Vue dev server         | 8000  | HTTP     | Vite frontend (development only)                 |
| node_exporter          | 9100  | HTTP     | Host metrics (CPU/RAM/disk/network)              |
| Prometheus             | 9090  | HTTP     | Metrics time-series DB                           |
| Grafana                | 3000  | HTTP     | Dashboards and alerts                            |

---

## Configuration files

Located in `server/core/configs/` and copied to `build/bin/` on each build:

- **`db_config.json`** — PostgreSQL connection settings
- **`web_config.json`** — HTTP port and `storage_root` path (default: `"storage"`, relative to server binary)
- **`grpc_config.json`** — gRPC addresses for each service

---

## Storage directory

On each build, the following structure is created in `build/bin/`:

```
storage/
├── Общее/          # Shared folder (accessible to all employees)
└── Тест/
    └── test.txt    # Test file created automatically at build time
```

`web_config.json` sets `"storage_root": "storage"`, resolved relative to the server binary location.

The SQL seed script (`sql/file_server_schema.sql`) registers these folders; `sql/file_server_test_data.sql` registers the test file in the database.

---

## Architecture

```
main() — Control Thread (signal handlers, shutdown flag)
    │
    ├── HTTP Thread (Crow, port 50501)
    │       └── RequestRouter
    │               ├── AuthService           -> PostgreSQL
    │               ├── ProfileService        -> PostgreSQL
    │               ├── MessengerService      -> gRPC :50502
    │               ├── MailService           -> gRPC :50503
    │               ├── FileManagerService    -> gRPC :50504
    │               ├── BoardService          -> gRPC :50505
    │               └── CalendarService       -> gRPC :50506
    │
    ├── gRPC Thread: MessengerService   (async, port 50502) -> PostgreSQL
    ├── gRPC Thread: MailService        (sync,  port 50503) -> PostgreSQL
    ├── gRPC Thread: FileManagerService (sync,  port 50504) -> PostgreSQL + filesystem
    ├── gRPC Thread: BoardService       (sync,  port 50505) -> PostgreSQL
    ├── gRPC Thread: CalendarService    (sync,  port 50506) -> PostgreSQL
    └── gRPC Thread: TelemostService    (sync,  port 50507) -> in-memory (rooms + signal queues)
```

Layer architecture is used throughout: **transport layer** (Crow HTTP, gRPC) → **service layer** (business logic) → **data layer** (PostgreSQL via libpqxx, filesystem).

---

## Database tables

Base tables (created by `sql_generator.cpp` on first run):
- `Employees` (with `avatar_path VARCHAR(1024)`), `Departments`, `EmployeeDepartments`
- `sessions` (opaque token + `expires_at`)
- `Chats`, `ChatParticipants`, `Messages`
- `Boards`, `BoardColumns`, `BoardCards`, `BoardAuditLog`
- `Admins`, `AdminSessions`, `AdminAuditLog`
- `FileServerFolders`, `FileServerFiles`, `FileServerAuditLog`
- `EventCalendar`

Mail tables (`sql/mail_schema.sql`):
- `MailFolders(folder_id, user_id, name, is_system, created_at)`
- `Mails(mail_id, sender_id, sender_email, sender_name, receiver_id, receiver_email, subject, body, attached_file, folder_id, sent_at, is_read)`

File server tables (`sql/file_server_schema.sql`):
- `Admins`, `AdminSessions`
- `FileServerFolders(folder_id, name, parent_id, fs_path, allowed_employee_ids, is_shared)`
- `FileServerFiles(file_id, folder_id, name, fs_path, size_bytes, uploaded_by, uploaded_at)`
- `FileServerAuditLog`, `AdminAuditLog`

Calendar tables (`sql/calendar_schema.sql`):
- `EventCalendar(event_id, user_id, title, event_date BIGINT, event_time VARCHAR(8), department_id INT, is_read BOOL, created_at BIGINT)`

---

## REST API reference

All endpoints are served by the Crow HTTP server on port **50501** under `/api/v1`.

### Authentication & Profile

| Method | Endpoint               | Description                          |
|--------|------------------------|--------------------------------------|
| POST   | `/api/v1/auth/login`   | Login with email + password → opaque token |
| GET    | `/api/v1/profile`      | Get employee profile by `user_id`          |
| POST   | `/api/v1/profile/avatar` | Upload avatar image (multipart/form-data) |

### Messenger

| Method | Endpoint                     | Description                          |
|--------|------------------------------|--------------------------------------|
| GET    | `/api/v1/messenger/history`  | Fetch chat messages (polling)        |
| POST   | `/api/v1/messenger/send`     | Send a message                       |

### Mail

| Method | Endpoint                         | Description                    |
|--------|----------------------------------|--------------------------------|
| POST   | `/api/v1/mail/send`              | Send an email                  |
| GET    | `/api/v1/mail/list`              | List mails in a folder         |
| POST   | `/api/v1/mail/read`              | Mark mail as read              |
| DELETE | `/api/v1/mail/delete`            | Delete a mail                  |
| POST   | `/api/v1/mail/move`              | Move mail to another folder    |
| GET    | `/api/v1/mail/folders`           | List folders for a user        |
| POST   | `/api/v1/mail/folders/create`    | Create a custom folder         |
| PUT    | `/api/v1/mail/folders/rename`    | Rename a folder                |
| DELETE | `/api/v1/mail/folders/delete`    | Delete a folder                |

### File Manager (user)

| Method | Endpoint                     | Description                          |
|--------|------------------------------|--------------------------------------|
| GET    | `/api/v1/files/folders`      | List accessible folders              |
| GET    | `/api/v1/files/contents`     | List folder contents                 |
| POST   | `/api/v1/files/upload`       | Upload a file (multipart/form-data)  |
| GET    | `/api/v1/files/download`     | Download a file (attachment)         |
| GET    | `/api/v1/files/rawdownload`  | Download a file (inline/preview)     |
| DELETE | `/api/v1/files/delete`       | Delete a file                        |

### Boards (Kanban)

| Method | Endpoint                          | Description                    |
|--------|-----------------------------------|--------------------------------|
| GET    | `/api/v1/boards`                  | List boards for a user         |
| GET    | `/api/v1/boards/get`              | Get board with columns + cards |
| POST   | `/api/v1/boards/create`           | Create a board                 |
| PUT    | `/api/v1/boards/update`           | Update board metadata          |
| DELETE | `/api/v1/boards/delete`           | Delete a board                 |
| POST   | `/api/v1/boards/columns/create`   | Create a column (admin only)   |
| PUT    | `/api/v1/boards/columns/update`   | Rename a column (admin only)   |
| DELETE | `/api/v1/boards/columns/delete`   | Delete a column (admin only)   |
| POST   | `/api/v1/boards/cards/create`     | Create a card                  |
| PUT    | `/api/v1/boards/cards/update`     | Update a card                  |
| PUT    | `/api/v1/boards/cards/move`       | Move card to another column    |
| DELETE | `/api/v1/boards/cards/delete`     | Delete a card                  |
| GET    | `/api/v1/boards/employees`        | List employees for assignment  |

### Calendar

| Method | Endpoint                              | Description                         |
|--------|---------------------------------------|-------------------------------------|
| GET    | `/api/v1/calendar/events`             | Get events for a user/month         |
| POST   | `/api/v1/calendar/events/create`      | Create an event                     |
| POST   | `/api/v1/calendar/events/read`        | Mark event as read                  |
| DELETE | `/api/v1/calendar/events/delete`      | Delete an event                     |
| GET    | `/api/v1/calendar/upcoming`           | Get upcoming events (next 3 days)   |
| GET    | `/api/v1/calendar/department-head`    | Check if user is department head    |

### Telemost (Video calls)

| Method | Endpoint                          | Description                                  |
|--------|-----------------------------------|----------------------------------------------|
| POST   | `/api/v1/telemost/rooms`          | Create a new room → `{ room_id }`            |
| POST   | `/api/v1/telemost/rooms/join`     | Join an existing room                        |
| POST   | `/api/v1/telemost/rooms/close`    | Close room, notify all participants          |
| POST   | `/api/v1/telemost/signal`         | Send WebRTC signal (offer/answer/ICE/leave)  |
| GET    | `/api/v1/telemost/signals`        | Poll signals for a user (destructive read)   |

### Admin panel

| Method | Endpoint                          | Description                         |
|--------|-----------------------------------|-------------------------------------|
| GET    | `/admin`                          | Serve admin panel HTML              |
| POST   | `/api/v1/admin/login`             | Admin login → `AdminSessions` token |
| GET    | `/api/v1/admin/validate`          | Validate admin session token        |
| GET    | `/api/v1/admin/sessions`          | List all active user sessions       |
| DELETE | `/api/v1/admin/sessions/revoke`   | Force-revoke a user session         |
| GET    | `/api/v1/admin/folders`           | List all folders                    |
| GET    | `/api/v1/admin/folders/contents`  | List folder contents (admin)        |
| POST   | `/api/v1/admin/folders/create`    | Create a folder                     |
| PUT    | `/api/v1/admin/folders/edit`      | Edit folder name / permissions      |
| DELETE | `/api/v1/admin/folders/delete`    | Delete a folder                     |
| GET    | `/api/v1/admin/employees`         | List all employees                  |
| GET    | `/api/v1/admin/logs`              | View file server audit log          |
| GET    | `/api/v1/client-config`           | Return API base URL to client       |
| POST   | `/api/v1/admin/client-config`     | Update client API base URL          |

---

## Deployment

### Which ports to expose publicly

| Port  | Expose to internet? | Reason                                      |
|-------|---------------------|---------------------------------------------|
| 50501 | **Yes**             | REST API — clients connect here             |
| 8000  | Yes (dev only)      | Vite dev server; use Nginx in production    |
| 50502–50506 | **No**        | Internal gRPC — loopback only              |
| 5432  | No                  | PostgreSQL — local only                     |

### Open firewall ports (Ubuntu/Debian)

```bash
sudo ufw allow 8000/tcp    # Vite dev server
sudo ufw allow 50501/tcp   # Crow HTTP API
sudo ufw enable
```

### Configure client for a remote server

Create `client/.env.local` with the public IP of the server:

```bash
echo 'VITE_API_BASE=http://<SERVER_IP>:50501/api/v1' > client/.env.local
```

### Start Vite accessible from the network

```bash
npm run dev -- --host --port 8000
# Network: http://<SERVER_IP>:8000
```

### Run server in background (screen)

```bash
# Backend
screen -S backend
cd build/bin && ./server
# Select 2 (Start), then Ctrl+A D to detach

# Frontend
screen -S frontend
cd client && npm run dev -- --host --port 8000
# Ctrl+A D to detach

# Reattach
screen -r backend
screen -r frontend
```

### Production with Nginx + HTTPS (self-signed)

Build and copy the static client, then configure Nginx as a reverse proxy:

```bash
# Build client
echo 'VITE_API_BASE=https://<SERVER_IP>/api/v1' > client/.env.local
npm run build --prefix client

# Copy static files
sudo mkdir -p /var/www/pulse
sudo cp -r client/dist/. /var/www/pulse/
sudo chown -R www-data:www-data /var/www/pulse

# Generate self-signed certificate
sudo mkdir -p /etc/nginx/ssl
sudo openssl req -x509 -nodes -days 365 -newkey rsa:2048 \
  -keyout /etc/nginx/ssl/pulse.key \
  -out    /etc/nginx/ssl/pulse.crt \
  -subj   "/C=RU/O=Pulse/CN=<SERVER_IP>"
```

Nginx config (`/etc/nginx/sites-available/pulse`):

```nginx
server {
    listen 80 default_server;
    return 301 https://$host$request_uri;
}
server {
    listen 443 ssl default_server;
    ssl_certificate     /etc/nginx/ssl/pulse.crt;
    ssl_certificate_key /etc/nginx/ssl/pulse.key;
    ssl_protocols       TLSv1.2 TLSv1.3;

    root  /var/www/pulse;
    index index.html;

    location / { try_files $uri $uri/ /index.html; }

    location /api/ {
        proxy_pass       http://127.0.0.1:50501;
        proxy_set_header Host $host;
        proxy_read_timeout 60s;
    }
}
```

```bash
sudo ln -sf /etc/nginx/sites-available/pulse /etc/nginx/sites-enabled/pulse
sudo nginx -t && sudo systemctl restart nginx
```

Only backend needs to run; Nginx serves the static files itself.

---

## Monitoring

Prometheus, Grafana, and node_exporter run alongside the application via Docker Compose:

```bash
docker compose up -d prometheus grafana node_exporter

# Grafana:       http://localhost:3000  (admin / admin)
# Prometheus:    http://localhost:9090
# node_exporter: http://localhost:9100/metrics
```

| Component     | Port | Purpose                                       |
|---------------|------|-----------------------------------------------|
| node_exporter | 9100 | Host metrics: CPU, RAM, disk I/O, network     |
| Prometheus    | 9090 | Time-series DB; scrapes node_exporter every 15s |
| Grafana       | 3000 | Dashboards and alerts; datasource: Prometheus |

Crow logs every HTTP request/response to stdout:
```
[INFO] Request:  <IP> HTTP/1.1 GET /api/v1/boards
[INFO] Response: /api/v1/boards?user_id=1 200 0
```
Capture with `./server 2>&1 | tee pulse.log` for log-based analysis.

---

## Troubleshooting

| Symptom | Check |
|---------|-------|
| "Connection refused" on port 8000 | `ss -tlnp \| grep 8000` — is Vite running? |
| API returns errors in browser console | `ss -tlnp \| grep 50501` — is backend running? |
| CORS error | Check `VITE_API_BASE` in `.env.local` — no trailing slash |
| `VITE_API_BASE` not applied | File must be named `.env.local`; restart Vite after changes |
| PostgreSQL refuses connection | Check `pg_hba.conf`: `host all all 127.0.0.1/32 md5`; restart PG |
| Port already in use | `sudo lsof -i :<PORT>` then `kill -9 <PID>` |
| `column "avatar_path" does not exist` | Run: `ALTER TABLE Employees ADD COLUMN IF NOT EXISTS avatar_path VARCHAR(1024);` |
| Profile returns 404 | Same as above — `avatar_path` column missing from `Employees` |
| gRPC service not reachable | Check `grpc_config.json` addresses match the running service ports |
| Admin panel login fails | Ensure `Admins` table has at least one row (created during install) |

---

## Building variants

```bash
# Debug (default)
cmake -B build -S .
cmake --build build --parallel

# Release
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

---

## Docker setup

```bash
docker-compose up -d
# Brings up PostgreSQL at localhost:5432

# Build and run server in Docker
docker build -f Dockerfile.server -t pulse-server .
docker run -p 50501:50501 pulse-server
```

---

## Dependencies

All managed via vcpkg (`vcpkg.json`):

| Library        | Purpose                          |
|----------------|----------------------------------|
| gRPC           | Remote Procedure Calls           |
| protobuf       | Message serialization            |
| Crow           | HTTP framework (header-only)     |
| libpqxx        | PostgreSQL C++ client            |
| yaml-cpp       | YAML config parsing              |
| nlohmann_json  | JSON processing                  |
| jsoncpp        | JSON processing                  |
| errors         | Custom error-handling library    |
| kvalog         | Structured logging               |
| GTest          | Unit testing                     |

---

## License

© 2026 Kirill Maltsev

Дипломный проект по теме «Клиент-серверное приложение по реализации деловых коммуникаций внутри компании».

**Last updated:** March 24, 2026

---
---

# Pulse — Корпоративная платформа делового общения

Серверная часть на **C++17 / gRPC / Crow** и клиент на **Vue 3** — внутрикорпоративная система для сотрудников.

Функциональность:
- **HTTP API** (Crow, порт 50501) — авторизация, профили, мессенджер, почта, файлы, доски, календарь
- **gRPC-сервисы** — MessengerService (50502), MailService (50503), FileManagerService (50504), BoardService (50505), CalendarService (50506)
- **Vue 3 SPA** (`client/`) — полноценный веб-интерфейс с Vite dev-сервером
- **Панель администратора** — статический HTML `server/admin/index.html` (управление файловым сервером)
- **Установщик** (`installer/`) — автоматизированные скрипты развёртывания для Linux и Windows
- **Корректное завершение** — signal-aware shutdown с управлением потоками

---

## Быстрый старт

### Требования

- CMake >= 3.21
- Компилятор C++17 (GCC 14 на Linux)
- vcpkg для управления зависимостями
- PostgreSQL на `localhost:5432`
- Node.js >= 18 + npm (для Vue-клиента)

### Сборка

```bash
cd /path/to/Diploma
cmake -B build -S .
cmake --build build --parallel
```

После успешной сборки в `build/bin/` появятся:
- **`server`** — основной бинарь (HTTP + все gRPC-сервисы)
- Копии конфигов: `db_config.json`, `web_config.json`, `grpc_config.json`
- Копия панели администратора: `admin/index.html`
- **Директория хранилища**: `storage/` с подпапками `Общее/` и `Тест/`; `storage/Тест/test.txt` — тестовый файл

### Запуск

При запуске сервер показывает **интерактивное меню управления**:

```bash
./build/bin/server
```

```
=== Corporate Messenger — Control Panel ===
1. Install  (generate database schema)
2. Start    (web :50501 + messenger :50502 + mail :50503 + files :50504)
3. Shutdown
4. Exit
===========================================
Choose an option (1-4):
```

- **Пункт 1** — генерация базовой SQL-схемы (выполнить один раз при первом развёртывании)
- **Пункт 2** — запуск всех сервисов (HTTP + 5 gRPC-потоков)
- **Пункт 3** — запрос на плановое завершение работы
- **Пункт 4** — выход из процесса

```bash
# Запустить Vue-клиент (режим разработки)
cd client
npm install
npm run dev
# открыть http://localhost:8000
```

> **Примечание:** HTTP-порт жёстко задан `50501` в `main.cpp` (`policy::webServerPort`).
> Поле `port` в `web_config.json` для HTTP-сервера в данный момент не используется.

### Настройка базы данных

Параметры по умолчанию из `server/core/configs/db_config.json`:

```json
{ "host": "localhost", "port": 5432, "dbname": "pulse", "user": "pulse", "password": "postgres" }
```

Создать пользователя и базу данных PostgreSQL:

```bash
sudo -u postgres psql <<EOF
CREATE USER pulse WITH PASSWORD 'postgres';
CREATE DATABASE pulse ENCODING 'UTF8' TEMPLATE template0;
GRANT ALL PRIVILEGES ON DATABASE pulse TO pulse;
EOF
```

Сгенерировать и применить базовую схему через меню сервера (пункт 1), затем применить дополнительные схемы:

```bash
# Таблицы файлового сервера + тестовые данные
psql -h localhost -U pulse -d pulse -f sql/file_server_schema.sql
psql -h localhost -U pulse -d pulse -f sql/file_server_test_data.sql

# Таблицы почты
psql -h localhost -U pulse -d pulse -f sql/mail_schema.sql

# Таблицы календаря
psql -h localhost -U pulse -d pulse -f sql/calendar_schema.sql
```

---

## Структура проекта

```
Diploma/
├── CMakeLists.txt                        # Конфигурация сборки
├── CMakePresets.json                     # CMake-пресеты
├── vcpkg.json                            # vcpkg-манифест зависимостей
├── docker-compose.yml                    # PostgreSQL + окружение разработки
├── Dockerfile.server                     # Docker-образ серверного бинаря
├── build_installer.sh                    # Скрипт сборки архива установщика
│
├── server/
│   ├── core/
│   │   ├── main.cpp                      # Точка входа: запуск HTTP + gRPC потоков
│   │   ├── configs/
│   │   │   ├── db_config.json            # Параметры подключения к PostgreSQL
│   │   │   ├── web_config.json           # HTTP-порт, storage_root
│   │   │   └── grpc_config.json          # Адреса gRPC-сервисов
│   │   ├── server_on_off/
│   │   │   ├── on_off.hpp                # Обработчики сигналов, флаг завершения
│   │   │   └── on_off.cpp
│   │   └── installation/
│   │       └── sql_generator.cpp         # Генерация базовой схемы БД при первом запуске
│   │
│   ├── common/
│   │   └── config_loader.cpp             # Загрузчик JSON-конфигурации
│   │
│   ├── admin/
│   │   └── index.html                    # Панель администратора (управление файлами)
│   │
│   └── web_core/
│       ├── web_server/
│       │   └── web_server.cpp            # HTTP-сервер Crow, регистрация маршрутов
│       ├── request_router/
│       │   └── request_router.cpp        # Диспетчер HTTP → gRPC
│       ├── auth_service/
│       │   └── auth_service.cpp          # Аутентификация сотрудников через PostgreSQL
│       ├── messenger_service/
│       │   └── messenger_service.cpp     # Асинхронный gRPC-мессенджер (порт 50502)
│       ├── mail_service/
│       │   └── mail_service.cpp          # gRPC-почта (порт 50503)
│       ├── file_manager_service/
│       │   └── file_manager_service.cpp  # gRPC-файловый сервер (порт 50504)
│       ├── board_service/
│       │   └── board_service.cpp         # gRPC-доски задач (порт 50505)
│       ├── calendar_service/
│       │   └── calendar_service.cpp      # gRPC-календарь (порт 50506)
│       └── services/
│           └── profile_service/
│               └── profile_service.cpp   # Сервис профилей сотрудников
│
├── client/
│   ├── src/
│   │   ├── views/
│   │   │   ├── AuthView.vue              # Страница авторизации
│   │   │   ├── MainView.vue              # Главная / дашборд
│   │   │   ├── MessengerView.vue         # Корпоративный чат
│   │   │   ├── MailView.vue              # Почтовый клиент
│   │   │   ├── FileView.vue              # Файловый менеджер
│   │   │   ├── BoardView.vue             # Канбан-доски задач
│   │   │   ├── CalendarView.vue          # Календарь событий
│   │   │   ├── TelemostView.vue          # Видеозвонки (UI-заглушка)
│   │   │   └── ProfileView.vue           # Профиль и настройки
│   │   ├── components/
│   │   │   └── AppSidebar.vue            # Боковая панель навигации (SVG-иконки, уведомления)
│   │   ├── stores/
│   │   │   └── session.js                # Pinia store — сессия пользователя
│   │   ├── router/
│   │   │   └── index.js                  # Маршруты + guard авторизации
│   │   └── api.js                        # API_BASE с авто-определением адреса сервера
│   ├── package.json
│   └── vite.config.js                    # Порт 8000, алиас @→src
│
├── sql/
│   ├── file_server_schema.sql            # Таблицы файлового сервера + начальные папки
│   ├── file_server_test_data.sql         # Тестовые файлы
│   ├── mail_schema.sql                   # Таблицы почты
│   └── calendar_schema.sql              # Таблицы календаря
│
├── installer/
│   ├── install.py                        # Мастер установки на Python
│   ├── install_linux.sh                  # Скрипт установки для Linux
│   └── install_windows.ps1              # Скрипт установки для Windows
│
└── style/
    ├── CODESTYLE(1).md                   # Руководство по стилю C++
    ├── ARCHITECTURE.md                   # Принципы архитектуры
    ├── BUILD.md                          # Справочник по инструментам сборки
    └── GIT.md                            # Git-процесс разработки
```

---

## Сетевые порты

| Сервис                 | Порт  | Протокол | Назначение                                      |
|------------------------|-------|----------|-------------------------------------------------|
| HTTP API               | 50501 | HTTP     | Crow web-сервер (все REST-эндпоинты)            |
| MessengerService       | 50502 | gRPC     | Асинхронный мессенджер реального времени        |
| MailService            | 50503 | gRPC     | Корпоративная почта (отправка/получение/папки)  |
| FileManagerService     | 50504 | gRPC     | Загрузка/скачивание/просмотр файлов             |
| BoardService           | 50505 | gRPC     | Канбан-доски, колонки, карточки                 |
| CalendarService        | 50506 | gRPC     | События, отдел. и личный календарь              |
| PostgreSQL             | 5432  | TCP      | База данных                                     |
| Vue dev-сервер         | 8000  | HTTP     | Vite frontend (только разработка)               |

---

## Конфигурационные файлы

Расположены в `server/core/configs/`, копируются в `build/bin/` при каждой сборке:

- **`db_config.json`** — параметры подключения к PostgreSQL
- **`web_config.json`** — HTTP-порт и путь `storage_root` (по умолчанию `"storage"`, относительно бинаря)
- **`grpc_config.json`** — адреса всех gRPC-сервисов

---

## Хранилище файлов

При каждой сборке в `build/bin/` создаётся следующая структура:

```
storage/
├── Общее/       # Общая папка (доступна всем сотрудникам)
└── Тест/
    └── test.txt # Тестовый файл, создаётся автоматически при сборке
```

`web_config.json` указывает `"storage_root": "storage"` — путь разрешается относительно бинаря сервера.

Скрипт `sql/file_server_schema.sql` регистрирует папки в базе данных; `sql/file_server_test_data.sql` — тестовый файл.

---

## Архитектура

```
main() — Управляющий поток (обработчики сигналов, флаг завершения)
    │
    ├── HTTP-поток (Crow, порт 50501)
    │       └── RequestRouter
    │               ├── AuthService           -> PostgreSQL
    │               ├── ProfileService        -> PostgreSQL
    │               ├── MessengerService      -> gRPC :50502
    │               ├── MailService           -> gRPC :50503
    │               ├── FileManagerService    -> gRPC :50504
    │               ├── BoardService          -> gRPC :50505
    │               └── CalendarService       -> gRPC :50506
    │
    ├── gRPC-поток: MessengerService   (async, порт 50502) -> PostgreSQL
    ├── gRPC-поток: MailService        (sync,  порт 50503) -> PostgreSQL
    ├── gRPC-поток: FileManagerService (sync,  порт 50504) -> PostgreSQL + файловая система
    ├── gRPC-поток: BoardService       (sync,  порт 50505) -> PostgreSQL
    └── gRPC-поток: CalendarService    (sync,  порт 50506) -> PostgreSQL
```

Применяется слоистая архитектура: **транспортный слой** (Crow HTTP, gRPC) → **сервисный слой** (бизнес-логика) → **слой данных** (PostgreSQL через libpqxx, файловая система).

---

## Таблицы базы данных

Базовые таблицы (создаются `sql_generator.cpp` при первом запуске):
- `Employees`, `Departments`, `Positions`
- `Chats`, `ChatMembers`, `Messages`
- `Boards`, `BoardColumns`, `BoardCards`, `BoardAuditLog`

Таблицы почты (`sql/mail_schema.sql`):
- `MailFolders(folder_id, user_id, name, is_system, created_at)`
- `Mails(mail_id, sender_id, sender_email, sender_name, receiver_id, receiver_email, subject, body, attached_file, folder_id, sent_at, is_read)`

Таблицы файлового сервера (`sql/file_server_schema.sql`):
- `Admins`, `AdminSessions`
- `FileServerFolders(folder_id, name, parent_id, fs_path, allowed_employee_ids, is_shared)`
- `FileServerFiles(file_id, folder_id, name, fs_path, size_bytes, uploaded_by, uploaded_at)`
- `FileServerAuditLog`, `AdminAuditLog`

Таблицы календаря (`sql/calendar_schema.sql`):
- `EventCalendar(event_id, user_id, title, event_date BIGINT, event_time VARCHAR(8), department_id INT, is_read BOOL, created_at BIGINT)`

---

## Справочник REST API

Все эндпоинты обслуживаются Crow HTTP-сервером на порту **50501** по пути `/api/v1`.

### Аутентификация и профиль

| Метод | Эндпоинт               | Описание                              |
|-------|------------------------|---------------------------------------|
| POST  | `/api/v1/auth/login`   | Вход по email + пароль → JWT          |
| GET   | `/api/v1/profile`      | Профиль сотрудника по `user_id`       |

### Мессенджер

| Метод | Эндпоинт                     | Описание                              |
|-------|------------------------------|---------------------------------------|
| GET   | `/api/v1/messenger/history`  | История сообщений чата (поллинг)      |
| POST  | `/api/v1/messenger/send`     | Отправить сообщение                   |

### Почта

| Метод  | Эндпоинт                         | Описание                          |
|--------|----------------------------------|-----------------------------------|
| POST   | `/api/v1/mail/send`              | Отправить письмо                  |
| GET    | `/api/v1/mail/list`              | Список писем в папке              |
| POST   | `/api/v1/mail/read`              | Отметить письмо как прочитанное   |
| DELETE | `/api/v1/mail/delete`            | Удалить письмо                    |
| POST   | `/api/v1/mail/move`              | Переместить письмо в папку        |
| GET    | `/api/v1/mail/folders`           | Список папок пользователя         |
| POST   | `/api/v1/mail/folders/create`    | Создать пользовательскую папку    |
| PUT    | `/api/v1/mail/folders/rename`    | Переименовать папку               |
| DELETE | `/api/v1/mail/folders/delete`    | Удалить папку                     |

### Файловый менеджер (пользовательский)

| Метод  | Эндпоинт                     | Описание                                    |
|--------|------------------------------|---------------------------------------------|
| GET    | `/api/v1/files/folders`      | Список доступных папок                      |
| GET    | `/api/v1/files/contents`     | Содержимое папки                            |
| POST   | `/api/v1/files/upload`       | Загрузить файл (multipart/form-data)        |
| GET    | `/api/v1/files/download`     | Скачать файл (как вложение)                 |
| GET    | `/api/v1/files/rawdownload`  | Скачать файл (inline / предпросмотр)        |
| DELETE | `/api/v1/files/delete`       | Удалить файл                                |

### Доски задач (Канбан)

| Метод  | Эндпоинт                          | Описание                          |
|--------|-----------------------------------|-----------------------------------|
| GET    | `/api/v1/boards`                  | Список досок пользователя         |
| GET    | `/api/v1/boards/get`              | Доска с колонками и карточками    |
| POST   | `/api/v1/boards/create`           | Создать доску                     |
| PUT    | `/api/v1/boards/update`           | Обновить метаданные доски         |
| DELETE | `/api/v1/boards/delete`           | Удалить доску                     |
| POST   | `/api/v1/boards/columns/create`   | Создать колонку (только admin)    |
| PUT    | `/api/v1/boards/columns/update`   | Переименовать колонку (admin)     |
| DELETE | `/api/v1/boards/columns/delete`   | Удалить колонку (admin)           |
| POST   | `/api/v1/boards/cards/create`     | Создать карточку                  |
| PUT    | `/api/v1/boards/cards/update`     | Обновить карточку                 |
| PUT    | `/api/v1/boards/cards/move`       | Переместить карточку в колонку    |
| DELETE | `/api/v1/boards/cards/delete`     | Удалить карточку                  |
| GET    | `/api/v1/boards/employees`        | Список сотрудников для назначения |

### Календарь

| Метод  | Эндпоинт                              | Описание                              |
|--------|---------------------------------------|---------------------------------------|
| GET    | `/api/v1/calendar/events`             | События пользователя за месяц         |
| POST   | `/api/v1/calendar/events/create`      | Создать событие                       |
| POST   | `/api/v1/calendar/events/read`        | Отметить событие как прочитанное      |
| DELETE | `/api/v1/calendar/events/delete`      | Удалить событие                       |
| GET    | `/api/v1/calendar/upcoming`           | Ближайшие события (3 дня)             |
| GET    | `/api/v1/calendar/department-head`    | Проверить, является ли пользователь руководителем |

### Панель администратора

| Метод  | Эндпоинт                          | Описание                              |
|--------|-----------------------------------|---------------------------------------|
| GET    | `/admin`                          | Панель администратора (HTML)          |
| POST   | `/api/v1/admin/login`             | Вход администратора                   |
| GET    | `/api/v1/admin/validate`          | Проверить сессию администратора       |
| GET    | `/api/v1/admin/folders`           | Список всех папок                     |
| GET    | `/api/v1/admin/folders/contents`  | Содержимое папки (admin)              |
| POST   | `/api/v1/admin/folders/create`    | Создать папку                         |
| PUT    | `/api/v1/admin/folders/edit`      | Изменить права на папку               |
| DELETE | `/api/v1/admin/folders/delete`    | Удалить папку                         |
| GET    | `/api/v1/admin/employees`         | Список сотрудников                    |
| GET    | `/api/v1/admin/logs`              | Журнал аудита                         |
| GET    | `/api/v1/client-config`           | Вернуть API base URL клиенту          |
| POST   | `/api/v1/admin/client-config`     | Обновить API base URL для клиента     |

---

## Развёртывание

### Какие порты открывать наружу

| Порт        | Открыть в интернет? | Причина                                                |
|-------------|---------------------|--------------------------------------------------------|
| 50501       | **Да**              | REST API — клиенты подключаются сюда                   |
| 8000        | Да (только dev)     | Vite dev-сервер; в продакшне используйте Nginx         |
| 50502–50506 | **Нет**             | Внутренние gRPC — только loopback внутри сервера       |
| 5432        | Нет                 | PostgreSQL — только локально                           |

### Открыть порты (Ubuntu/Debian)

```bash
sudo ufw allow 8000/tcp    # Vite dev-сервер
sudo ufw allow 50501/tcp   # Crow HTTP API
sudo ufw enable
```

### Настроить клиент для удалённого сервера

Создать `client/.env.local` с публичным IP сервера:

```bash
echo 'VITE_API_BASE=http://<IP_СЕРВЕРА>:50501/api/v1' > client/.env.local
```

### Запустить Vite с доступом из сети

```bash
npm run dev -- --host --port 8000
# Network: http://<IP_СЕРВЕРА>:8000
```

### Запуск в фоне (screen)

```bash
# Backend
screen -S backend
cd build/bin && ./server
# Выбрать 2 (Start), затем Ctrl+A D для отсоединения

# Frontend
screen -S frontend
cd client && npm run dev -- --host --port 8000
# Ctrl+A D

# Вернуться к сессии
screen -r backend
screen -r frontend
```

### Продакшен с Nginx + HTTPS (self-signed)

```bash
# Собрать клиент
echo 'VITE_API_BASE=https://<IP_СЕРВЕРА>/api/v1' > client/.env.local
npm run build --prefix client

# Скопировать статику
sudo mkdir -p /var/www/pulse
sudo cp -r client/dist/. /var/www/pulse/
sudo chown -R www-data:www-data /var/www/pulse

# Создать сертификат
sudo mkdir -p /etc/nginx/ssl
sudo openssl req -x509 -nodes -days 365 -newkey rsa:2048 \
  -keyout /etc/nginx/ssl/pulse.key \
  -out    /etc/nginx/ssl/pulse.crt \
  -subj   "/C=RU/O=Pulse/CN=<IP_СЕРВЕРА>"
```

Конфиг Nginx (`/etc/nginx/sites-available/pulse`):

```nginx
server {
    listen 80 default_server;
    return 301 https://$host$request_uri;
}
server {
    listen 443 ssl default_server;
    ssl_certificate     /etc/nginx/ssl/pulse.crt;
    ssl_certificate_key /etc/nginx/ssl/pulse.key;
    ssl_protocols       TLSv1.2 TLSv1.3;

    root  /var/www/pulse;
    index index.html;

    location / { try_files $uri $uri/ /index.html; }

    location /api/ {
        proxy_pass       http://127.0.0.1:50501;
        proxy_set_header Host $host;
        proxy_read_timeout 60s;
    }
}
```

```bash
sudo ln -sf /etc/nginx/sites-available/pulse /etc/nginx/sites-enabled/pulse
sudo nginx -t && sudo systemctl restart nginx
```

Vite не нужен — Nginx раздаёт статику сам. Запускается только `./server` → пункт 2.

---

## Диагностика

| Симптом | Что проверить |
|---------|---------------|
| "Connection refused" на порту 8000 | `ss -tlnp \| grep 8000` — запущен ли Vite? |
| API возвращает ошибки в консоли браузера | `ss -tlnp \| grep 50501` — запущен ли backend? |
| CORS-ошибка | Проверить `VITE_API_BASE` в `.env.local` — нет ли лишнего `/` в конце |
| `VITE_API_BASE` не применяется | Файл должен называться `.env.local`; перезапустить Vite после изменений |
| PostgreSQL отклоняет подключения | Проверить `pg_hba.conf`: `host all all 127.0.0.1/32 md5`; перезапустить PG |
| Порт уже занят | `sudo lsof -i :<ПОРТ>` → `kill -9 <PID>` |

---

## Варианты сборки

```bash
# Debug (по умолчанию)
cmake -B build -S .
cmake --build build --parallel

# Release
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

---

## Docker

```bash
# Поднять PostgreSQL
docker-compose up -d

# Собрать и запустить сервер в Docker
docker build -f Dockerfile.server -t pulse-server .
docker run -p 50501:50501 pulse-server
```

---

## Установщик

```bash
# Linux
bash installer/install_linux.sh

# Windows (PowerShell)
.\installer\install_windows.ps1

# Python (кросс-платформенно)
python3 installer/install.py
```

Установщик копирует бинарь сервера и конфиги, применяет схемы БД, создаёт структуру хранилища.

---

## Зависимости

Управляются через vcpkg (`vcpkg.json`):

| Библиотека     | Назначение                              |
|----------------|-----------------------------------------|
| gRPC           | Удалённые вызовы процедур               |
| protobuf       | Сериализация сообщений                  |
| Crow           | HTTP-фреймворк (header-only)            |
| libpqxx        | C++-клиент PostgreSQL                   |
| yaml-cpp       | Парсинг YAML-конфигов                   |
| nlohmann_json  | Обработка JSON                          |
| jsoncpp        | Обработка JSON                          |
| errors         | Библиотека обработки ошибок             |
| kvalog         | Структурированное логирование           |
| GTest          | Юнит-тестирование                       |

---

## Модули клиента (Vue 3)

| Модуль          | Файл                  | Описание                                                          |
|-----------------|-----------------------|-------------------------------------------------------------------|
| Авторизация     | `AuthView.vue`        | Вход по email + пароль, JWT-токен                                 |
| Дашборд         | `MainView.vue`        | Приветствие, быстрый доступ к 8 разделам                          |
| Мессенджер      | `MessengerView.vue`   | Групповые чаты с полингом, вложения, оптимистичный рендер         |
| Почта           | `MailView.vue`        | Папки, список писем, просмотр, написание, ответ, вложения         |
| Файлы           | `FileView.vue`        | Дерево папок, навигация, загрузка файлов (drag-and-drop)          |
| Доски           | `BoardView.vue`       | Канбан, drag-and-drop карточек, роли admin/member                 |
| Календарь       | `CalendarView.vue`    | Месячная сетка, личные и отдел. события, дедлайны задач           |
| Видеозвонки     | `TelemostView.vue`    | UI-заглушка (WebRTC не реализован)                                |
| Профиль         | `ProfileView.vue`     | Данные профиля, смена темы, минимал. режим, выход                 |

---

## Лицензия

© 2026 Кирилл Мальцев

Дипломный проект по теме «Клиент-серверное приложение по реализации деловых коммуникаций внутри компании».

**Последнее обновление:** 24 марта 2026 г.
