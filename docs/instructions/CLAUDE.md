# Pulse — корпоративная коммуникационная платформа

## Стек

- **Frontend**: Vue 3 (Composition API) + Pinia + Vue Router — `client/`
- **Backend**: C++17, Crow (HTTP), gRPC (protobuf3), pqxx (PostgreSQL), nlohmann/json, jsoncpp — `server/`
- **БД**: PostgreSQL 12+. Схема генерируется в `server/core/installation/sql_generator.cpp`
- **Сборка сервера**: CMake (GCC 14). Особенность: в tuple-возвратах использовать `nlohmann::json{}` вместо `{}`
- **Деплой**: Docker (`dist/pulse-installer/`), скрипт `install.sh`

## Архитектура

HTTP-сервер (Crow, порт 50501) → `request_router.cpp` → gRPC-клиенты к микросервисам.

### gRPC-сервисы (порты)

| Порт  | Сервис             | Режим | Proto-файл                          |
|-------|--------------------|-------|-------------------------------------|
| 50502 | MessengerService   | async | `server/core/proto/messenger/`      |
| 50503 | MailService        | sync  | `server/core/proto/mail/`           |
| 50504 | FileManagerService | sync  | `server/core/proto/file_manager/`   |
| 50505 | BoardService       | sync  | `server/core/proto/board/`          |
| 50506 | CalendarService    | sync  | `server/core/proto/calendar/`       |

Telemost (видеозвонки) — ещё один gRPC-сервис, адрес из `grpc_config.json`.

### Конфиги сервера (в рабочей директории сервера)

- `db_config.json` — подключение к PostgreSQL
- `grpc_config.json` — адреса всех gRPC-сервисов
- `web_config.json` — `storage_root` (корень файлового хранилища)

## Структура каталогов

```
server/
  core/
    installation/sql_generator.cpp   — генерация DDL + seed-данных
    proto/                           — .proto-файлы по модулям
  web_core/
    request_router/                  — HTTP → gRPC мост, маршрутизация API
    auth_service/                    — аутентификация (sessions, tokens)
    board_service/                   — доски задач (Kanban)
    calendar_service/                — календарь событий
    file_manager_service/            — файловый менеджер
    mail_service/                    — внутренняя почта
    messenger_service/               — мессенджер (чаты, сообщения)
    telemost_service/                — видеозвонки
    web_server/                      — запуск Crow
  admin/index.html                   — админ-панель (статика, /admin)

client/src/
  views/
    AuthView.vue                     — авторизация
    MainView.vue                     — главная
    MessengerView.vue                — мессенджер
    MailView.vue                     — почта
    FileView.vue                     — файловый менеджер
    BoardView.vue                    — доски задач (Kanban)
    CalendarView.vue                 — календарь
    TelemostView.vue                 — видеозвонки
    ProfileView.vue                  — профиль
    ConnectView.vue                  — подключение к серверу
  components/
    AppSidebar.vue                   — боковое меню (SVG-иконки, без эмодзи)
  stores/
    session.js                       — Pinia-хранилище сессии (userId — int)
  router/index.js                    — маршруты
```

## Схема БД (основные таблицы)

- **Departments** — отделы (department_id, name, description, head_id)
- **Employees** — сотрудники (employee_id, full_name, email UNIQUE, position, password_hash, accessible_folders JSONB, avatar_path, status)
- **EmployeeDepartments** — связь сотрудник↔отдел (M:N)
- **sessions** — auth-токены (token, employee_id, expires_at)
- **Chats / ChatParticipants / Messages** — мессенджер (reply_to_message_id, attached_file_path)
- **Mail** — внутренняя почта (sender_id, receiver_id, cc_employee_ids JSONB, attached_files JSONB)
- **FileServerFolders / FileServerFiles** — файловый менеджер (is_shared, allowed_employee_ids JSONB)
- **FileServerAuditLog / AdminAuditLog** — аудит файлового сервера
- **Admins / AdminSessions** — администраторы файлового сервера
- **Boards / BoardColumns / BoardCards / BoardAuditLog** — Kanban-доски (member_ids/admin_ids JSONB, priority: low/medium/high)
- **EventCalendar** — события календаря (event_date BIGINT, department_id: 0=личное, >0=отдел)

## API

Базовый URL: `http://localhost:50501/api/v1`

Маршруты определены в `request_router.cpp`. Примеры:
- `/auth/login`, `/auth/logout`, `/auth/check`
- `/messenger/...` — чаты, сообщения
- `/mail/...` — почта
- `/files/...` — файловый менеджер
- `/boards`, `/boards/get`, `/boards/create`, `/boards/columns/...`, `/boards/cards/...`
- `/calendar/events`, `/calendar/events/create`, `/calendar/upcoming`, `/calendar/department-head`

## Правила кодирования

- В C++ backend: `nlohmann::json{}` вместо `{}` при возврате из функций в tuple
- В Vue-компонентах AppSidebar: только SVG-иконки, без эмодзи
- userId в Pinia-сторе хранится как int (не строка)
