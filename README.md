# Pulse — Corporate Communication Platform

**C++23 / gRPC / Crow** backend + **Vue 3** frontend for a corporate intranet system.

Provides:
- **HTTP API** (Crow, port 50501) — authentication, profiles, messenger, mail, files, boards
- **gRPC services** — MessengerService (50502), MailService (50503), FileManagerService (50504), BoardService (50505)
- **Vue 3 SPA** (`client/`) — full web interface with Vite dev server
- **Admin panel** — static HTML at `build/bin/admin/index.html` (file server administration)
- **Signal-aware shutdown** with graceful thread management

---

## Quick start

### Prerequisites

- CMake >= 3.21
- C++23 compiler (GCC 14 on Linux)
- vcpkg for dependency management
- PostgreSQL running on `localhost:5432`
- Node.js + npm (for the Vue client)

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

```bash
# Start the server
./build/bin/server

# Start the Vue client (development)
cd client
npm install
npm run dev
# open http://localhost:5173
```

### Database setup

Apply the base schema (generated on first server run via `sql_generator.cpp`), then apply additional schemas:

```bash
# File server tables + seed data
psql -U admin -d corporate_system -f sql/file_server_schema.sql

# Mail tables
psql -U admin -d corporate_system -f sql/mail_schema.sql
```

`sql/file_server_schema.sql` also truncates existing file-server data and seeds the initial folder structure (`storage`, `Общее`, `Тест`) and a test file.

---

## Project structure

```
Diploma/
├── CMakeLists.txt                        # Build configuration
├── CMakePresets.json                     # CMake presets
├── vcpkg.json                            # vcpkg manifest
├── docker-compose.yml                    # PostgreSQL + dev setup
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
│   │   │   └── ProfileView.vue           # User profile
│   │   ├── components/
│   │   │   └── AppSidebar.vue            # Navigation sidebar (SVG icons)
│   │   └── stores/
│   │       └── session.js                # Pinia session store
│   ├── package.json
│   └── vite.config.js
│
├── sql/
│   ├── file_server_schema.sql            # File server tables + seed data
│   └── mail_schema.sql                   # Mail tables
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

| Service                | Port  | Protocol | Purpose                               |
|------------------------|-------|----------|---------------------------------------|
| HTTP API               | 50501 | HTTP     | Crow web server (all REST endpoints)  |
| MessengerService       | 50502 | gRPC     | Async real-time messenger             |
| MailService            | 50503 | gRPC     | Corporate mail (send/receive/folders) |
| FileManagerService     | 50504 | gRPC     | File upload/download/listing          |
| BoardService           | 50505 | gRPC     | Kanban boards, columns, cards         |
| PostgreSQL             | 5432  | TCP      | Database                              |
| Vue dev server         | 5173  | HTTP     | Vite frontend (development only)      |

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

The SQL seed script (`sql/file_server_schema.sql`) registers these folders and the test file in the database.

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
    │               └── BoardService          -> gRPC :50505
    │
    ├── gRPC Thread: MessengerService   (async, port 50502) -> PostgreSQL
    ├── gRPC Thread: MailService        (sync,  port 50503) -> PostgreSQL
    ├── gRPC Thread: FileManagerService (sync,  port 50504) -> PostgreSQL + filesystem
    └── gRPC Thread: BoardService       (sync,  port 50505) -> PostgreSQL
```

Layer architecture is used throughout: **transport layer** (Crow HTTP, gRPC) → **service layer** (business logic) → **data layer** (PostgreSQL via libpqxx, filesystem).

---

## Database tables

Base tables (created by `sql_generator.cpp` on first run):
- `Employees`, `Departments`, `Positions`
- `Chats`, `ChatMembers`, `Messages`
- `Boards`, `BoardColumns`, `BoardCards`, `BoardAuditLog`

Mail tables (`sql/mail_schema.sql`):
- `MailFolders(folder_id, user_id, name, is_system, created_at)`
- `Mails(mail_id, sender_id, sender_email, sender_name, receiver_id, receiver_email, subject, body, attached_file, folder_id, sent_at, is_read)`

File server tables (`sql/file_server_schema.sql`):
- `Admins`, `AdminSessions`
- `FileServerFolders(folder_id, name, parent_id, fs_path, allowed_employee_ids, is_shared)`
- `FileServerFiles(file_id, folder_id, name, fs_path, size_bytes, uploaded_by, uploaded_at)`
- `FileServerAuditLog`, `AdminAuditLog`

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

**Last updated:** March 5, 2026
