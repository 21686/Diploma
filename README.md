# 📦 Pulse – Corporate Messaging & Profile System

A **C++23 / gRPC / Crow**‑based backend for a corporate intranet system.

Provides:
* **HTTP frontend** (Crow) for web API: authentication, profiles, messenger
* **Async gRPC messenger service** with PostgreSQL persistence
* **Web client** (HTML/JS) in `client/web`
* **Signal-aware shutdown** with graceful thread management

---

## 🚀 Quick start

### Prerequisites
* CMake ≥ 3.21
* C++23 compiler (g++-14)
* vcpkg for dependency management
* PostgreSQL server running on `localhost:5432`

### Build

```bash
cd /path/to/Diploma
cmake -B build -S .
cmake --build build --parallel
```

Two binaries will be created in `build/bin/`:
* **`server`** – Main HTTP API server + messenger bridge (port **50501**)
* **`messenger_server`** – Standalone gRPC messenger daemon (port **50502**)

### Run

```bash
# Terminal 1: Start async gRPC messenger service
./build/bin/messenger_server

# Terminal 2: Start main HTTP server
./build/bin/server

# Terminal 3: Serve the web client (multiple ways)
# * Simple python command (no dependencies):
#     # run this from the **project root** so the relative path points at the
#     # actual web folder; from elsewhere adjust the path accordingly.
#     python3 -m http.server 8000 --directory client/web
#     # (if you are already in the `client` directory use `--directory web` or
#     # provide the absolute path `/home/kirill/Desktop/Diploma/client/web`)
#     # then open http://localhost:8000/authorisation/authorisation.html
# * Python helper script (better: launches browser automatically):
#     python3 client/serve.py
#     # port can be changed with the PORT env variable
# * Node.js helper (if you prefer/install Node):
#     cd client && npm install && npm start
#     # listens on port 50502, redirects / to login
#
# Serving via HTTP ensures all pages share the same origin and
# localStorage tokens persist when switching tabs.
#
# Note: the helper servers default to port 50502. If you see an error
# about the address already in use, another process is listening there.
# Either stop that process or start the server with a different port:
#
#     PORT=6000 python3 client/server.py
#
# or set `PORT` before running the Node.js server.
```

Press **Ctrl+C** in either terminal to gracefully shut down all services.

---

## 📂 Project structure

```
Diploma/
├── CMakeLists.txt                     # Build configuration
├── CMakePresets.json                  # CMake presets
├── vcpkg.json                         # vcpkg manifest
├── docker-compose.yml                 # PostgreSQL + dev setup
├── Dockerfile                         # Container build
│
├── server/
│   ├── core/
│   │   ├── main.cpp                   # Entry point: starts worker threads
│   │   ├── server_on_off/
│   │   │   ├── on_off.hpp            # Signal handlers, shutdown flag
│   │   │   └── on_off.cpp
│   │   └── installation/
│   │       └── sql_generator.cpp      # DB schema generation (stub)
│   │
│   └── web_core/
│       ├── web_server/
│       │   ├── web_server.hpp         # Crow app setup
│       │   └── web_server.cpp         # Route definitions
│       ├── request_router/
│       │   ├── request_router.hpp     # HTTP request dispatcher
│       │   └── request_router.cpp     # JSON parsing, service calls
│       ├── auth_service/
│       │   ├── auth_service.hpp       # User authentication
│       │   └── auth_service.cpp       # DB credential checks
│       ├── messenger_service/
│       │   ├── messenger_service.hpp  # gRPC client + async server
│       │   ├── messenger_service.cpp  # Message send/retrieve logic
│       │   └── messenger_server_main.cpp  # Standalone server entry point
│       └── initialize_service/
│           └── web_initialize.cpp     # Web init stubs
│
├── client/
│   └── web/
│       ├── authorisation/
│       │   ├── authorisation.html     # Login form
│       │   └── authorisation.js       # Auth fetch logic
│       ├── main_page/
│       │   └── main.html              # Dashboard
│       ├── messanger/
│       │   ├── messanger.html         # Messenger UI
│       │   └── messanger.js           # Message send/retrieve
│       └── profile/
│           ├── profile.html           # User profile
│           └── profile.js             # Profile data fetch
│
├── generated/
│   └── messenger/
│       ├── messenger.pb.cc/h          # Protobuf: message definitions
│       └── messenger.grpc.pb.cc/h     # gRPC: service stubs
│
├── ports/
│   ├── errors/                        # Custom error library
│   ├── kvalog/                        # Custom logging library
│   └── versions/
│
└── README.md (this file)
```

---

## 🔧 File-by-file breakdown

### `server/core/main.cpp`
**Purpose:** Entry point. Orchestrates startup of HTTP and gRPC worker threads.

**Key methods/functions:**
* `StartServers()` – launches two `std::thread`s:
  1. HTTP server thread (calls `WebServer::Start()`)
  2. gRPC messenger thread (calls `RunAsyncMessengerServer()`)
* Control thread owns the shutdown flag and waits for SIGINT/SIGTERM

**Config constants:**
```cpp
webServerPort = 50501
messengerGrpcAddress = "0.0.0.0:50502"
messengerWorkerThreads = 2
```

---

### `server/core/server_on_off/on_off.hpp` & `.cpp`
**Purpose:** Manages application lifecycle via signal handlers and a global shutdown flag.

**Key components:**
* `std::atomic<bool> shutdownFlag` – shared shutdown state
* `InitializeSignalHandlers()` – registers SIGINT/SIGTERM handlers
* `Run()` – control thread main loop; waits for shutdown signal
* `RequestShutdown()` – async request to shut down
* `IsShutdownRequested()` – check shutdown state

**Design:** All worker threads poll `IsShutdownRequested()` to exit cleanly.

---

### `server/web_core/web_server/web_server.hpp` & `.cpp`
**Purpose:** HTTP server skeleton (Crow framework). Defines HTTP routes, CORS headers.

**Key methods:**
* `Create(port)` – factory function
* `Start()` – runs Crow app in a separate thread
* `Stop()` – gracefully stops HTTP server
* `setupRoutes()` – registers handler lambdas for each endpoint:
  - `POST /api/v1/auth/login` (AUTH request)
  - `GET /api/v1/profile` (GET profile data)
  - Combined OPTIONS/POST handler to prevent preflight routing issues
* `addCorsHeaders(res)` – injects CORS headers into every response

**Route handlers dispatch to `RequestRouter`.**

---

### `server/web_core/request_router/request_router.hpp` & `.cpp`
**Purpose:** Central dispatcher for HTTP requests. Parses JSON, validates input, routes to business logic.

**Key classes/methods:**
* `RequestRouter` singleton
* `HandleAuthRequest(req, res)` – POST /auth/login
  - Validates `email`, `password` fields
  - Calls `AuthService::Authenticate()`
  - Returns JSON with token or error
* `HandleProfileRequest(req, res)` – GET /profile
  - Returns hardcoded profile data
* `HandleMessengerSend(req, res)` – POST → `MessengerService::SendMessage()`
* `HandleMessengerHistory(req, res)` – GET → `MessengerService::GetHistory()`
* Helper methods:
  - `parseJsonBody(str, out)` – JSON parsing wrapper
  - `validateRequestType(json, expected)` – checks `requestType` field
  - `writeJson(res, code, json)` – sends JSON response
  - `writeError(res, code, msg)` – sends error response

**Key config:**
```cpp
MessengerGrpcAddress = "localhost:"  // ⚠ incomplete; should be "localhost:50502"
ConnectionString = "host=localhost port=5432 dbname=corporate_system user=postgres password=admin"
```

---

### `server/web_core/auth_service/auth_service.hpp` & `.cpp`
**Purpose:** User authentication against PostgreSQL.

**Key methods:**
* `Authenticate(json)` – main public method
  - Validates email/password fields
  - Queries DB for employee with matching email
  - Returns (token, error) tuple
* `validateInput(json, email, password)` – field validation
* `verifyCredentials(email, password)` – DB lookup
  - **⚠ Security note:** currently skips password checking (stub)
  - Only verifies employee exists and status='работает'
* `generateToken(email)` – returns JWT stub: `"jwt_stub_for_" + email`

**Database config:**
```cpp
Connection string: "host=localhost port=5432 dbname=corporate_system user=postgres password=postgres"
Query: SELECT full_name FROM Employees WHERE email = $1 AND status = 'работает'
```

**⚠ TODO:** Implement proper password hashing (bcrypt) in production.

---

### `server/web_core/messenger_service/messenger_service.hpp` & `.cpp`
**Purpose:** gRPC messenger service wrapper + async server implementation.

**Classes:**
1. **`MessengerService`** (gRPC client wrapper)
   * `Create(grpcAddress)` – factory method
   * `SendMessage(json)` – POST message to chat
     - Validates sender_id, chat_id, text/file content
     - Builds protobuf `ChatMessage`
     - Calls gRPC stub `SendMessage()`
   * `GetHistory(chatId, limit, offset, afterMessageId)` – retrieve messages
   * Helper methods: `validateSendPayload()`, `buildProtoMessage()`, `protoToJson()`

2. **`SendMessageCallState`** (async RPC handler)
   * Implements state machine: REQUEST → FINISH
   * `Proceed(ok)` – called by gRPC completion queue on each event
   * Validates message, saves to DB (stub), responds asynchronously

3. **`GetChatHistoryCallState`** (async RPC handler)
   * Similar state machine for history retrieval

4. **`AsyncMessengerServer`** (gRPC server)
   * `Create(address, workerThreadCount)` – factory
   * `start()` – builds gRPC server + completion queue
   * `workerLoop()` – thread function: pulls events from CQ, dispatches to handlers
   * `Shutdown()` – graceful shutdown with deadline

5. **`RunAsyncMessengerServer(address, threadCount, shutdownFlag)`**
   * Convenience wrapper that creates server and blocks until `shutdownFlag` is set

**Policy constants:**
```cpp
maxTextLength = 10000
maxFilePathLength = 1024
defaultHistoryLimit = 50
```

---

### `server/web_core/messenger_service/messenger_server_main.cpp`
**Purpose:** Entry point for standalone messenger gRPC daemon.

**Does:**
* Initializes signal handlers for SIGINT/SIGTERM
* Calls `RunAsyncMessengerServer()` on address `"0.0.0.0:50502"` with 2 worker threads
* Waits for global shutdown flag

**Logs:** "Starting standalone messenger gRPC server..."

---

### `server/web_core/initialize_service/web_initialize.cpp`
**Purpose:** Placeholder for web server initialization tasks.

**Current state:** Stub; could be extended for DB schema setup, caching, etc.

---

### `client/web/authorisation/authorisation.html` & `.js`
**Purpose:** Login UI + client-side form handling.

**HTML form fields:**
* Email input
* Password input
* Submit button
* Result message div

**JS logic (authorisation.js):**
* Form submit event listener
* Validates email/password (non-empty, valid email format)
* Sends `POST http://localhost:50501/api/v1/auth/login` with JSON:
  ```json
  {
    "requestType": "authRequest",
    "email": "user@example.com",
    "password": "password"
  }
  ```
* On success: stores token in `localStorage`, redirects to `main_page/main.html`
* On error: displays error message from server

---

### `client/web/main_page/main.html`
**Purpose:** Dashboard after login.

**Features:** Placeholder for post-auth content.

---

### `client/web/messanger/messanger.html` & `.js`
**Purpose:** Messaging UI and message send/retrieve logic.

**messanger.js methods:**
* Sends/retrieves messages via `/api/v1/messenger/send` and `/api/v1/messenger/history` endpoints
* Displays conversation history

---

### `client/web/profile/profile.html` & `.js`
**Purpose:** User profile display.

**profile.js:** Fetches `/api/v1/profile` and displays user info.

---

### `generated/messenger/messenger.pb.{cc,h}` & `messenger.grpc.pb.{cc,h}`
**Purpose:** Auto‑generated protobuf + gRPC C++ code.

**Defines:**
* `ChatMessage` – message structure (sender_id, chat_id, text_content, attached_file_path, etc.)
* `SendMessageResponse` – (message_id, sent_at)
* `GetChatHistoryRequest` – (chat_id, limit, offset, after_message_id)
* `GetChatHistoryResponse` – (messages array)
* gRPC service stubs for client & server

---

## 🔐 Configuration & secrets map

### Network ports

| Service | Port | Address | Purpose |
|---------|------|---------|---------|
| HTTP API | **50501** | `localhost:50501` | Crow web server (routes, auth, profile) |
| gRPC messenger | **50502** | `0.0.0.0:50502` | Async messenger service |
| PostgreSQL | **5432** | `localhost:5432` | Database |
| Web client | **8000** (optional) | `localhost:8000` | Python HTTP server for client files |

### Database credentials

| Module | User | Password | Database | Host | Port | Purpose |
|--------|------|----------|----------|------|------|---------|
| `auth_service.cpp` | `postgres` | `postgres` | `corporate_system` | `localhost` | 5432 | User authentication |
| `request_router.cpp` | `postgres` | `admin` | `corporate_system` | `localhost` | 5432 | Messenger bridge + history |

**Connection strings:**
```
auth_service:
  host=localhost port=5432 dbname=corporate_system user=postgres password=postgres

request_router:
  host=localhost port=5432 dbname=corporate_system user=postgres password=admin
```

> ⚠ **Security warning:** Passwords are hardcoded in source. Use environment variables in production.

### Miscellaneous config

| Parameter | Value | Location |
|-----------|-------|----------|
| HTTP server port | 50501 | `main.cpp` |
| gRPC address | `0.0.0.0:50502` | `main.cpp` + `messenger_server_main.cpp` |
| Messenger worker threads | 2 | `main.cpp` |
| Max text message length | 10,000 chars | `messenger_service.cpp` policy |
| Max file path length | 1,024 chars | `messenger_service.cpp` policy |
| Default history limit | 50 messages | `messenger_service.cpp` policy |
| CORS allowed origin | `*` | `web_server.cpp` |
| JWT token format | `jwt_stub_for_<email>` | `auth_service.cpp` |
| gRPC server deadline | 2 seconds | `messenger_service.cpp` Shutdown() |

---

## 🏗 Architecture

```
┌──────────────────────────────────────────────────────────────────┐
│                    main() — Control Thread                        │
│                   (signal handlers, shutdown flag)                │
└────────────────────┬──────────────────────────────────────────────┘
                     │
         ┌───────────┴───────────┐
         ▼                       ▼
    Worker Thread 1         Worker Thread 2
    HTTP Web Server (50501) gRPC Messenger (50502)
         │                       │
         ├─ Crow                 ├─ AsyncMessengerServer
         ├─ RequestRouter        ├─ CompletionQueue
         ├─ AuthService          └─ 2 worker threads
         └─ MessengerService           (pull from CQ)
               (gRPC stub)
                  │ (localhost:50502)
                  └─◄───────────────────────────────┐
                                              gRPC RPC calls

   Browser ──HTTP──► Crow ──► RequestRouter ──► AuthService ──► PostgreSQL
               ▲                                ▲
               └────────JSON response───────────┘

   Browser ──HTTP──► Crow ──► RequestRouter ──► MessengerService ──┐
               ▲                            (gRPC client)           │
               └──────JSON response─────────────────────────────────┘
                                                  gRPC
```

---

## 🧪 Building variants

### Debug build (default)
```bash
cmake -B build -S .
cmake --build build
```

### Release build
```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

---

## 🐳 Docker setup

PostgreSQL is easiest to run via Docker Compose:

```bash
docker-compose up -d
# Brings up PostgreSQL at localhost:5432 with user=postgres, password=postgres
```

Then create tables (run SQL schema if not auto-generated):
```sql
CREATE TABLE IF NOT EXISTS Employees (
    employee_id SERIAL PRIMARY KEY,
    email VARCHAR(256) UNIQUE NOT NULL,
    password_hash VARCHAR(256),
    full_name VARCHAR(256),
    status VARCHAR(50) DEFAULT 'работает'
);
CREATE TABLE IF NOT EXISTS Chats (
    chat_id SERIAL PRIMARY KEY,
    ...
);
CREATE TABLE IF NOT EXISTS Messages (
    message_id SERIAL PRIMARY KEY,
    sender_id INT NOT NULL REFERENCES Employees(employee_id),
    chat_id INT NOT NULL REFERENCES Chats(chat_id),
    text_content TEXT,
    attached_file_path VARCHAR(1024),
    sent_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);
```

---

## 🚨 Known issues & TODOs

1. **Password checking disabled** – `auth_service.cpp` currently skips password verification (stub).
   - **Fix:** Implement bcrypt hashing and proper verification.

2. **Hardcoded DB credentials** – all passwords in source code.
   - **Fix:** Use environment variables or `.env` file.

3. **JWT token is a stub** – `generateToken()` returns `"jwt_stub_for_" + email`.
   - **Fix:** Use a real JWT library (e.g., `jwt-cpp`) with secret key.

4. **No SSL/TLS** – all HTTP and gRPC traffic is unencrypted.
   - **Fix:** Add TLS certificates and configure Crow + gRPC for HTTPS/secure channels.

5. **Incomplete gRPC address** – `request_router.cpp` has `MessengerGrpcAddress = "localhost:"` (missing port).
   - **Fix:** Should be `"localhost:50502"`.

6. **No unit tests** – codebase lacks test coverage.
   - **Fix:** Add GTest-based tests.

7. **CORS allows all origins** – `web_server.cpp` sets `Access-Control-Allow-Origin: *`.
   - **Fix:** In production, restrict to specific frontend domain.

8. **Async messenger server stubs DB** – `saveToDb()` and `loadFromDb()` use stub data.
   - **Fix:** Implement real pqxx transaction logic.

---

## 📚 Dependencies

All managed via vcpkg:

* `gRPC` – Remote Procedure Calls
* `protobuf` – Message serialization
* `Crow` – HTTP framework
* `libpqxx` – PostgreSQL C++ client
* `yaml-cpp` – YAML config parsing
* `jsoncpp` – JSON parsing
* `GTest` – Unit testing (optional)
* `errors` – Custom error library
* `kvalog` – Structured logging
* `spdlog` – Logger backend
* `fmt` – String formatting

---

## 🎯 Next steps

1. **Implement real authentication:**
   - Use bcrypt or Argon2 for password hashing.
   - Store user sessions or JWT tokens properly.

2. **Add database schema migration:**
   - Use Flyway or similar tool.

3. **Externalize configuration:**
   - Use `.env` file or environment variables.

4. **Add end-to-end tests:**
   - Test HTTP routes, gRPC calls, DB transactions.

5. **Implement real messenger backend:**
   - Replace stub DB methods with proper pqxx transactions.

6. **Add TLS/SSL:**
   - Secure production deployments.

7. **Add logging/observability:**
   - Structured logs, metrics, distributed tracing.

---

## 📝 License

© 2026 Kirill Maltsev

Дипломный проект по теме «Клиент-серверное приложение по реализации деловых коммуникаций внутри компании».

---

## 👥 Contributing

For internal development only. Follow the existing C++23 / Crow / gRPC conventions.

---

**Last updated:** February 27, 2026