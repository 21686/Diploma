# Pulse — корпоративная коммуникационная платформа

**Полнофункциональная система корпоративных коммуникаций и совместной работы с поддержкой мессенджера, почты, файлового хранилища, Kanban-досок и видеоконференций.**

---

## 📋 Документация проекта

### Основные руководства

| Документ | Назначение | Структуры |
|----------|-----------|----------|
| [README.md](../README.md) | Quick start, основные требования и инструкции по первому запуску | Требования, быстрая сборка, запуск, БД |
| [BUILD.md](BUILD.md) | Полная инструкция сборки дистрибутива (C++ + Node.js) | Требования к машине, CMake, vcpkg, npm, Docker |
| [INSTRUCTION.md](INSTRUCTION.md) | Развёртывание на VPS/сервер, Docker Compose, HTTPS, TURN-сервер | Docker, Nginx, SSL, Telemost setup, troubleshooting |
| [V2.0.md](../V2.0.md) | Release notes, deployment guide, system overview и архитектурная схема | Архитектура, модули, мониторинг, обновление сервера |

### Планирование и дизайн

| Документ | Назначение | Структуры |
|----------|-----------|----------|
| [client_crossplatform_plan.md](../client_crossplatform_plan.md) | План реализации кроссплатформенного клиента (PWA, Tauri, Capacitor, Android) | Таури, Capacitor, AppImage, .apk, ConnectView |
| [TODO.md](../TODO.md) | Список известных ошибок и задач для реализации | Баги, features, текущие проблемы |

### Архитектура и стиль кода

| Документ | Назначение | Структуры |
|----------|-----------|----------|
| [style/ARCHITECTURE.md](../style/ARCHITECTURE.md) | Архитектурные решения: Layer, Hexagonal, MVC | Слои, домены, сервисы |
| [style/BUILD.md](../style/BUILD.md) | Инструменты разработки: компилятор, CMake, Ninja, vcpkg, clang-format | GCC 14, CMake, Docker, C++23 |
| [style/CODESTYLE(1).md](../style/CODESTYLE(1).md) | Правила кодирования на C++ (OOP + FP, принцип единственной ответственности) | Order, OrderProcessor, чистые функции |
| [style/GIT.md](../style/GIT.md) | Правила контроля версий: ветки (feature/, hotfix/), коммиты [TASK-ID] | Main, develop, feature-branches |
| [style/PALETTE.md](../style/PALETTE.md) | Цветовая палитра (violet/purple), CSS переменные light/dark themes | #7c3aed, #a78bfa, CSS vars, avatars |

### База данных

| Документ | Назначение | Основные таблицы |
|----------|-----------|------------------|
| [database/DATABASE_SCHEMA.md](../database/DATABASE_SCHEMA.md) | ERD и полное описание схемы БД | Departments, Employees, Chats, Mail, Files, Boards, Calendar, Sessions |

---

## Стек

- **Frontend**: Vue 3 (Composition API) + Pinia + Vue Router — `client/`
- **Backend**: C++17, Crow (HTTP), gRPC (protobuf3), pqxx (PostgreSQL), nlohmann/json, jsoncpp — `server/`
- **БД**: PostgreSQL 12+. Схема генерируется в `server/core/installation/sql_generator.cpp`
- **Сборка сервера**: CMake (GCC 14). Особенность: в tuple-возвратах использовать `nlohmann::json{}` вместо `{}`
- **Деплой**: Docker Compose + установщик (`pulse-installer.tar.gz`), скрипт `install.sh`

## Архитектура

HTTP-сервер (Crow, порт 50501) → `request_router.cpp` → gRPC-клиенты к микросервисам.

**Архитектурная парадигма:** Layer Architecture (см. [style/ARCHITECTURE.md](../style/ARCHITECTURE.md))
- **Слой данных:** PostgreSQL с DDL-схемой, генерируемой в `sql_generator.cpp`
- **Слой сервисов:** gRPC-микросервисы (5 основных + Telemost)
- **Слой API:** HTTP Gateway (Crow) с маршрутизацией в `request_router.cpp`
- **Слой UI:** Vue 3 SPA с компонентами, роутингом и состоянием (Pinia)

### gRPC-сервисы (их порты и файлы)

| Порт  | Сервис | Режим | Proto-файлы | Имплементация |
|-------|--------|-------|-------------|---------------|
| 50502 | MessengerService | async | `server/core/proto/messenger/` | `server/web_core/messenger_service/` |
| 50503 | MailService | sync | `server/core/proto/mail/` | `server/web_core/mail_service/` |
| 50504 | FileManagerService | sync | `server/core/proto/file_manager/` | `server/web_core/file_manager_service/` |
| 50505 | BoardService | sync | `server/core/proto/board/` | `server/web_core/board_service/` |
| 50506 | CalendarService | sync | `server/core/proto/calendar/` | `server/web_core/calendar_service/` |
| 50507 | TelemostService | — | — | `server/web_core/telemost_service/` (адрес из `grpc_config.json`) |

### Конфиги сервера (в рабочей директории сервера)

- `db_config.json` — подключение к PostgreSQL (`host`, `port`, `dbname`, `user`, `password`)
- `grpc_config.json` — адреса всех gRPC-сервисов (хосты и порты)
- `web_config.json` — `storage_root` (корень файлового хранилища), HTTP port

## Структура каталогов проекта

### Backend (`server/`)

**Основной бинарник:** `server/web_core/web_server/main.cpp` — точка входа с интерактивным меню.

```
server/
├── core/
│   ├── installation/
│   │   └── sql_generator.cpp          ← Генерирует DDL-схему всех таблиц + seed-данные
│   ├── proto/                         ← .proto-файлы для gRPC (protobuf3)
│   │   ├── messenger/
│   │   ├── mail/
│   │   ├── file_manager/
│   │   ├── board/
│   │   ├── calendar/
│   │   └── telemost/
│   └── configs/
│       └── db_config.json             ← Шаблон конфига БД
│
├── web_core/
│   ├── request_router/
│   │   └── request_router.cpp         ← HTTP API Gateway, маршруты /api/v1/*
│   ├── auth_service/                  ← Аутентификация, JWT, сессии
│   │   └── auth_service.cpp
│   ├── board_service/                 ← Kanban-доски, колонки, карточки
│   │   └── board_service.cpp
│   ├── calendar_service/              ← События календаря (личные и по отделам)
│   │   └── calendar_service.cpp
│   ├── file_manager_service/          ← Файловый менеджер, права доступа
│   │   ├── file_manager_service.cpp
│   │   └── file_manager_admin.cpp     ← Админ-панель
│   ├── mail_service/                  ← Внутренняя почта, вложения
│   │   └── mail_service.cpp
│   ├── messenger_service/             ← Мессенджер, чаты, сообщения
│   │   └── messenger_service.cpp
│   ├── telemost_service/              ← Видеозвонки, WebRTC
│   │   └── telemost_service.cpp
│   ├── profile_service/               ← Профиль сотрудника
│   │   └── profile_service.cpp
│   ├── web_server/
│   │   └── main.cpp                   ← Запуск Crow, инициализация сервисов
│   └── admin/
│       └── index.html                 ← Админ-панель (статический HTML)
│
└── admin/
    └── index.html                     ← Копия админ-панели для сборки
```

**Ключевые структуры данных:** см. [database/DATABASE_SCHEMA.md](../database/DATABASE_SCHEMA.md)

### Frontend (`client/`)

**SPA-приложение на Vue 3 с Vite.**

```
client/
├── package.json                       ← npm зависимости (Vue 3, Pinia, Router, Vite)
├── vite.config.js                     ← Конфиг сборки
├── index.html                         ← Entry point
│
├── public/
│   ├── manifest.json                  ← PWA manifest
│   └── sw.js                          ← Service Worker для PWA
│
└── src/
    ├── main.js                        ← Bootstrap (Vue app init)
    ├── App.vue                        ← Root component, CSS vars (:root), theme
    ├── api.js                         ← API client, GET/POST/PUT/DELETE, auth headers
    │
    ├── views/                         ← Страницы приложения
    │   ├── AuthView.vue               ← Логин, регистрация
    │   ├── MainView.vue               ← Dashboard
    │   ├── MessengerView.vue          ← Чаты, сообщения
    │   ├── MailView.vue               ← Почта (inbox, draft, sent)
    │   ├── FileView.vue               ← Файловый менеджер
    │   ├── BoardView.vue              ← Kanban-доски
    │   ├── CalendarView.vue           ← Календарь событий
    │   ├── TelemostView.vue           ← Видеозвонки
    │   ├── ProfileView.vue            ← Профиль сотрудника
    │   └── ConnectView.vue            ← Подключение к серверу (настройка URL)
    │
    ├── components/
    │   ├── AppSidebar.vue             ← Боковое меню (только SVG-иконки, без эмодзи)
    │   └── [другие компоненты]        ← Переиспользуемые UI компоненты
    │
    ├── stores/
    │   └── session.js                 ← Pinia: userId (int), token, user data
    │
    └── router/
        └── index.js                   ← Маршруты (/auth, /main, /messenger и т.д.)
```

**Цветовая палитра:** см. [style/PALETTE.md](../style/PALETTE.md) (CSS переменные `--accent`, `--bg`, `--text` и т.д.)

### Конфигурация и установка (`installer/`, `packaging/`)

```
installer/
├── install_linux.sh                   ← Установщик для Linux
├── install_windows.ps1                ← Установщик для Windows (PowerShell)
├── install.py                         ← Python-скрипт переустановки/обновления
└── server                             ← Копия бинарника для упаковки
└── storage/                           ← Папка файлового хранилища (иерархия)

packaging/
├── db_config.json                     ← Шаблоны конфигов
├── grpc_config.json
├── web_config.json
├── docker-compose.yml                 ← Docker Compose для локального/production
├── pulse-server.service               ← Systemd сервис
├── pulse-admin.desktop                ← Desktop-файл
└── [другие скрипты]                   ← setup.py, start.sh, stop.sh и т.д.
```

### Сборка и генерация

```
CMakeLists.txt                         ← Главный конфиг CMake
CMakePresets.json                      ← CMake preset для быстрой конфигурации
build_client.sh                        ← Сборка Vue фронтенда
build_installer.sh                     ← Упаковка дистрибутива
Dockerfile                             ← Образ для локального тестирования
Dockerfile.server                      ← Production образ (Crow + gRPC)
docker-compose.yml                     ← Compose для local dev
```

### SQL-схемы (`sql/`)

```
sql/
├── calendar_schema.sql                ← Таблицы календаря (EventCalendar)
├── file_server_schema.sql             ← Таблицы файлового менеджера + аудит
├── mail_schema.sql                    ← Таблицы почты (MailFolders, Mails)
└── file_server_test_data.sql          ← Seed-данные для тестирования
```

### Документация (`docs/`)

См. раздел **📋 Документация проекта** выше.

---

## Схема БД (основные таблицы)

**Полное описание ERD:** [database/DATABASE_SCHEMA.md](../database/DATABASE_SCHEMA.md)

**Основные сущности:**

- **Departments** — отделы (department_id, name, description, head_id)
- **Employees** — сотрудники (employee_id, full_name, email UNIQUE, position, password_hash, accessible_folders JSONB, avatar_path, status)
- **EmployeeDepartments** — связь M:N между сотрудниками и отделами
- **sessions** — auth-токены (token, employee_id, expires_at, created_at)
- **Chats / ChatParticipants / Messages** — мессенджер (reply_to_message_id, attached_file_path, sent_at)
- **MailFolders / Mails** — внутренняя почта (sender_id, receiver_id, cc_employee_ids JSONB, attached_files JSONB, is_read)
- **Admins / AdminSessions** — администраторы файлового сервера
- **FileServerFolders / FileServerFiles** — иерархия файлов (is_shared, allowed_employee_ids JSONB)
- **FileServerAuditLog / AdminAuditLog** — аудит действий
- **Boards / BoardColumns / BoardCards / BoardAuditLog** — Kanban (member_ids/admin_ids JSONB, priority: low/medium/high)
- **EventCalendar** — события (event_date BIGINT, department_id: 0=личное, >0=отдел)

## API

**Базовый URL:** `http://localhost:50501/api/v1` (определено в `server/web_core/request_router/request_router.cpp`)

**Основные маршруты:**

| Категория | Маршруты | Служба | Описание |
|-----------|----------|--------|---------|
| Аутентификация | `/auth/login`, `/auth/logout`, `/auth/check` | HTTP (прямо в request_router) | Sessions, JWT, CORS |
| Мессенджер | `/messenger/chats`, `/messenger/messages`, `/messenger/send` | gRPC :50502 | Чаты, сообщения, file attachments |
| Почта | `/mail/folders`, `/mail/list`, `/mail/send`, `/mail/download` | gRPC :50503 | Inbox, Draft, Sent, вложения |
| Файлы | `/files/list`, `/files/upload`, `/files/download`, `/files/share` | gRPC :50504 | Иерархия папок, доступы, аудит |
| Доски | `/boards`, `/boards/get`, `/boards/create`, `/boards/columns/*`, `/boards/cards/*` | gRPC :50505 | Kanban-доски, приоритеты |
| Календарь | `/calendar/events`, `/calendar/events/create`, `/calendar/upcoming`, `/calendar/department-head` | gRPC :50506 | События, уведомления |
| Профиль | `/profile/me`, `/profile/update`, `/profile/avatar` | HTTP (auth_service) | Данные сотрудника |
| Видеозвонки | `/telemost/...` | gRPC :50507 | WebRTC, комнаты |

Все запросы используют JSON, авторизацию через `Authorization: Bearer <token>` и поддерживают CORS.

---

## Правила разработки

### Кодирование

**Для C++ backend** (см. [style/CODESTYLE(1).md](../style/CODESTYLE(1).md)):
- Парадигма: комбинация ООП (классы, инкапсуляция) и ФП (чистые функции, неизменяемость)
- Принцип единственной ответственности: один класс = одна задача, одна функция = одно действие
- Для tuple-возвратов использовать **`nlohmann::json{}`** вместо `{}`
- Методы документируются doxygen-комментариями (`/// @brief`, `/// @param`)
- Функции `FilterUnpaid()`, `ApplyDiscount()` — чистые функции без side-effects

**Для Vue/JS** (см. [style/PALETTE.md](../style/PALETTE.md)):
- Vue 3 Composition API, Pinia для состояния
- `AppSidebar.vue`: только SVG-иконки, без эмодзи
- userId в Pinia-сторе: тип `int`, не строка
- Все цвета через CSS переменные (`var(--accent)`, `var(--bg)`, `var(--text)`)

### Контроль версий

**Правила Git** (см. [style/GIT.md](../style/GIT.md)):
- **main** — production-ready код (после всех тестов)
- **develop** — основная ветка разработки
- **feature/**, **hotfix/**, **test/**, **experimental/** — вспомогательные ветки
- **Формат коммитов:** `[TASK-ID] Краткое описание` (пример: `[TASK-123] Fix messenger reply bug`)
- Каждый коммит = логически связанные изменения одной темы

### Инструменты разработки

**Настройка** (см. [style/BUILD.md](../style/BUILD.md)):
- **Компилятор:** GCC 14 на Linux, MSBuild на Windows
- **Система сборки:** CMake 3.21+ с файлом `CMakePresets.json`
- **Генератор:** Ninja (Linux) или Visual Studio (Windows)
- **Менеджер пакетов:** vcpkg для C++ библиотек
- **Форматирование:** clang-format
- **Статический анализ:** clang-tidy

---

## Быстрый старт

### Локальная разработка (Linux)

```bash
# 1. Установить зависимости
sudo apt-get install -y gcc-14 g++-14 cmake ninja-build pkg-config libssl-dev libpq-dev

# 2. Подготовить vcpkg
git clone https://github.com/microsoft/vcpkg.git ~/vcpkg
~/vcpkg/bootstrap-vcpkg.sh
export VCPKG_ROOT=~/vcpkg

# 3. Собрать сервер
cmake --preset amd64-linux-release
cmake --build build --config Release

# 4. Собрать клиент
cd client && npm install && npm run build && cd ..

# 5. Запустить
./build/bin/server
# → выбрать пункт 2 (Start)

# 6. Фронтенд (в отдельном терминале)
cd client && npm run dev
# → открыть http://localhost:8000
```

**详альнее:** см. [BUILD.md](BUILD.md) и [INSTRUCTION.md](INSTRUCTION.md)

### Развёртывание на VPS

```bash
# На машине разработчика:
bash build_installer.sh
scp dist/pulse-installer.tar.gz root@<IP>:/

# На сервере:
cd / && tar xzf pulse-installer.tar.gz
cd pulse-installer
sudo bash install.sh --terminal
```

**详альнее:** см. [INSTRUCTION.md](INSTRUCTION.md#3-запуск-через-установщик-рекомендуется) и [V2.0.md](../V2.0.md#обновление-сервера)

### Кроссплатформенный клиент

**План реализации:** [client_crossplatform_plan.md](../client_crossplatform_plan.md)

- **PWA** — развёртывается с сервером автоматически
- **Windows/Linux (Tauri 2)** — `.exe`, `.deb`, `.AppImage`
- **Android (Capacitor)** — `.apk`
- **Web** — обновлять через npm run build

---

## Известные проблемы и TODO

**Текущие ошибки и задачи:** см. [TODO.md](../TODO.md)

Основные:
- Ответы на сообщения теряются при обновлении страницы
- Нужен сервис редактирования сообщений (в течение 30 мин после отправки)
- Загруженные файлы меняют название — нужно сохранять оригинальное имя
- Ошибка 500 при добавлении участника на доску

---

## 📚 Справочник компонентов

### Backend: Основные классы и функции

- **`sql_generator.cpp`** — `GenerateDDL()`, `GenerateSeedData()` — создание схемы БД
- **`request_router.cpp`** — `HandleRequest()`, маршрутизация HTTP → gRPC
- **`auth_service.cpp`** — `Login()`, `ValidateToken()`, `CreateSession()`
- **`messenger_service.cpp`** — `SendMessage()`, `GetMessages()`, `CreateChat()`
- **`mail_service.cpp`** — `SendMail()`, `GetFolder()`, `DownloadAttachment()`
- **`file_manager_service.cpp`** — `UploadFile()`, `ShareFolder()`, `LogAction()`
- **`board_service.cpp`** — `CreateBoard()`, `UpdateCard()`, `GetBoard()`
- **`calendar_service.cpp`** — `CreateEvent()`, `GetUpcoming()`, `NotifyDepartment()`
- **`telemost_service.cpp`** — интеграция с WebRTC, управление комнатами

### Frontend: Основные компоненты и хуки

- **`App.vue`** — инициализация, CSS variables, темы, маршрутизация
- **`AppSidebar.vue`** — меню, навигация, user info (только SVG, без эмодзи)
- **`AuthView.vue`** — логин форма, валидация, сохранение токена
- **`MainView.vue`** — dashboard, быстрые ссылки на все модули
- **`MessengerView.vue`** — список чатов, история сообщений, real-time
- **`MailView.vue`** — папки (Inbox/Draft/Sent), поиск, вложения
- **`FileView.vue`** — explorer, права доступа, sharing
- **`BoardView.vue`** — Kanban-доски, drag-n-drop, приоритеты
- **`CalendarView.vue`** — календарь событий, уведомления, repeat
- **`TelemostView.vue`** — список участников, видеоstream, мute/share
- **`session.js` (Pinia)** — `userId` (int), `token`, `user` object

---

## 🔗 Внешние ссылки и зависимости

| Библиотека / Сервис | Версия | Использование |
|-------------------|--------|---------------|
| C++ | C++17 | Backend |
| Crow | latest | HTTP-сервер |
| gRPC | protobuf3 | Микросервисы |
| PostgreSQL | 12+ | База данных |
| pqxx | latest | C++ драйвер PostgreSQL |
| nlohmann/json | latest | JSON-сериализация |
| jsoncpp | latest | JSON-парсинг (альтернатива) |
| Vue | 3.x | Frontend SPA |
| Pinia | latest | State management |
| Vue Router | 4.x | Маршрутизация |
| Vite | latest | Build tool |
| Tauri | 2.x | Desktop app (в планах) |
| Capacitor | 6.x | Mobile app (в планах) |
| WebRTC | native | Видеозвонки (Telemost) |
| Docker | 20.10+ | Контейнеризация |
| Nginx | 1.18+ | Reverse proxy (опционально) |

---

## 📞 Контакты и поддержка

**Разработка:** Diploma Project Team  
**Версия:** 2.0.x  
**Статус:** Production (with ongoing development)

### Где найти помощь

1. **Ошибка/баг** — добавить в [TODO.md](../TODO.md)
2. **Новая функция** — обсудить в [V2.0.md](../V2.0.md#планы)
3. **Вопрос по кодированию** — см. [style/CODESTYLE(1).md](../style/CODESTYLE(1).md)
4. **Проблема при сборке** — см. [BUILD.md](BUILD.md#частые-проблемы)
5. **Проблема при деплое** — см. [INSTRUCTION.md](INSTRUCTION.md#16-частые-проблемы)

---

**Последнее обновление документации:** 17 апреля 2026 г.  
**Актуальность:** ✅ Соответствует версии 2.0 проекта Pulse
