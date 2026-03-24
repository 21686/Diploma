# Отчёт о доработке Pulse Corporate System

## 1. SPA-маршрутизация (CROW_CATCHALL_ROUTE)

**Проблема:** C++ сервер возвращал 404 на все Vue-маршруты (`/main`, `/messenger`, etc.).

**Решение:**
- Добавлен метод `RequestRouter::HandleSpaFallback` в `request_router.cpp` / `request_router.hpp`
- В `web_server.cpp` зарегистрирован `CROW_CATCHALL_ROUTE`, который для любого неизвестного GET-запроса отдаёт `public/index.html`
- Клиентский роутер (Vue Router в hash-режиме) обрабатывает навигацию на стороне браузера

---

## 2. Исправление типа `expires_at` / `created_at` в AdminSessions

**Проблема:** Колонка `expires_at` имеет тип `BIGINT` (Unix epoch), но INSERT передавал выражение типа `TIMESTAMP`, что вызывало ошибку PostgreSQL.

**Решение в `request_router.cpp`:**
- `expires_at`: `EXTRACT(EPOCH FROM NOW() + INTERVAL '8 hours')::bigint`
- `created_at`: добавлен в INSERT: `EXTRACT(EPOCH FROM NOW())::bigint`
- Проверка сессии: `expires_at > EXTRACT(EPOCH FROM NOW())::bigint`

---

## 3. Mutex для pqxx-соединений (FileManagerService)

**Проблема:** `pqxx::connection` не thread-safe — одновременные gRPC-вызовы вызывали ошибку "Started new transaction while transaction was still active".

**Решение:**
- В `file_manager_service.hpp` добавлен `mutable std::mutex dbMutex_`
- Перед каждым из 14 вхождений `pqxx::work tx{...}` добавлен `std::lock_guard<std::mutex> lock(this->dbMutex_)`

---

## 4. Ссылки в Admin Panel

**Проблема:** Навигационные ссылки на разделы клиентского приложения были захардкожены как `href="/#/messenger"` и вели на порт 50501 вместо настроенного клиентского URL.

**Решение в `server/admin/index.html`:**
- Все 8 ссылок переведены на `onclick="openClientLink('/route')"`
- Добавлена JS-функция `openClientLink(path)`: запрашивает `/api/v1/client-config`, извлекает `api_base`, убирает суффикс `/api/v1`, открывает `clientBase + '/#' + path` в новой вкладке
- Fallback: если конфиг недоступен — использует `window.location.hostname:50501`

---

## 5. Вкладка "Логи сервера" в Admin Panel

**Проблема:** В admin panel не было возможности просматривать серверные логи.

**Решение:**
- Добавлена вкладка "Логи сервера" с автообновлением каждые 5 секунд
- Логи читаются через endpoint `/api/server/log` (setup.py) — последние 200 строк
- Кнопка "Обновить" для ручного обновления

---

## 6. Вкладка "Настройки" в Admin Panel

**Проблема:** Не было способа сменить URL API для клиентского приложения через UI.

**Решение:**
- Добавлена вкладка "Настройки" с выбором режима Local / Remote
- В Remote-режиме задаётся IP сервера, формируется URL `http://IP:50501/api/v1`
- Конфиг сохраняется через `POST /api/v1/admin/client-config` в `client_config.json`
- Кнопка "Скачать .env.local" для разработки

---

## 7. Endpoint `/api/v1/client-config` и `/api/v1/admin/client-config`

**Добавлено в `request_router.cpp` / `web_server.cpp`:**
- `GET /api/v1/client-config` — возвращает `{"api_base": "..."}` из `client_config.json`
- `POST /api/v1/admin/client-config` — проверяет Bearer-токен, записывает новый `api_base`
- `client/src/api.js` переписан: при старте асинхронно подтягивает `api_base` с сервера

---

## 8. Замена emoji в MainView.vue

**Проблема:** Иконка профиля `👤` нарушала стиль (остальные иконки — SVG).

**Решение:** Заменена на inline SVG (контур человека: circle + path).

---

## 9. Messenger stub ID

**Статус:** Уже исправлен в `server/web_core/messenger_service/messenger_service.cpp` (используется в сборке). SQL: `INSERT INTO Messages (...) VALUES (...) RETURNING message_id, EXTRACT(EPOCH FROM sent_at)::bigint`.
Файл `server/core/client_connection/messenger/messenger_service.cpp` с `defaultMessageIdForStub = 12345` не включён в сборку (закомментирован в CMakeLists.txt).

---

## 10. Пересборка бинарника

После всех правок выполнена пересборка:
```
cmake --build build -j$(nproc)
```
Все 5 единиц компиляции пересобраны успешно. Бинарник задеплоен в `/opt/pulse/bin/server`.

---

## 9. Статические ассеты Vue (MIME type)

**Проблема:** Запросы `/assets/*.js` и `/assets/*.css` попадали в catch-all и получали `text/html` — браузер блокировал загрузку модулей.

**Решение:** Добавлен маршрут `CROW_ROUTE("/assets/<path>")` в `web_server.cpp` и метод `HandleStaticAsset()` в `request_router.cpp`. Определение MIME-типа по расширению (js, css, svg, png, ico, woff2, woff).

---

## 10. Таблица `sessions`

**Проблема:** При входе пользователя: `ERROR: relation "public.sessions" does not exist`.

**Решение:** Добавлена таблица `sessions` в `sql_generator.cpp` с полями `session_id`, `employee_id`, `token`, `expires_at`, `created_at` и индексами по `token`, `employee_id`, `expires_at`.

---

## 11. Удаление блока "Пользователь" из панели администратора

**Проблема:** В сайдбаре admin-панели дублировались ссылки на пользовательские сервисы (почта, мессенджер и т.д.), что не соответствует роли администратора.

**Решение:** Блок `<div class="user-nav">` полностью удалён из `server/admin/index.html`.

---

## 12. Функция `openClientLink()` в admin-панели

**Проблема:** Ссылки на клиентское приложение не работали — функция была не определена.

**Решение:** Добавлена JS-функция `openClientLink(path)`, которая запрашивает `/api/v1/client-config`, извлекает базовый URL клиентского приложения и открывает нужный маршрут в новой вкладке.

---

---

## 13. Docker-контейнеризация сервера

**Задача:** запустить C++-сервер в Docker-контейнере, чтобы обеспечить изоляцию зависимостей и одинаковое поведение на Linux и Windows.

**Решение:**

### `Dockerfile.server`
- Создан лёгкий runtime-образ (`ubuntu:25.10`) — без пересборки из исходников.
- Устанавливаются только runtime-зависимости: `libjsoncpp26`, `libstdc++6`, `libgcc-s1`.
- Готовый бинарник копируется из `installer/server`.
- Экспортируются порты 50501–50506 (HTTP + 5 gRPC-сервисов).
- Рабочая директория `/opt/pulse`; конфиги монтируются извне.

### Обновление `docker-compose.yml` (генерируется `setup.py`)
- Добавлен сервис `server` (image: `pulse-server:latest`) рядом с `postgres`.
- Порты 50501–50506 проброшены на хост.
- Конфиги монтируются как read-only: `db_config.json`, `web_config.json`, `grpc_config.json`.
- Хранилище файлов монтируется как `./storage:/opt/pulse/storage`.
- Оба сервиса в общей сети `pulse-network`.
- `server` зависит от `postgres` (condition: `service_healthy`).

### Обновление `setup.py`
- `db_config.json`: `host` всегда `pulse_postgres` (имя контейнера внутри Docker-сети).
- `_server_alive()`: проверяет статус контейнера через `docker inspect`.
- `_task_build_server_image()`: собирает образ `pulse-server:latest` перед первым запуском.
- `/api/server/start`: `docker compose up -d server` (с автоматической сборкой образа).
- `/api/server/stop`: `docker compose stop server`.
- `/api/server/restart`: `docker compose restart server`.
- `/api/server/build`: новый endpoint для ручной пересборки образа.
- Добавлен `_compose_cmd()` — определяет `docker compose` или `docker-compose`.

---

## 14. Кросс-платформенный установщик

**Задача:** пользователь запускает один файл-установщик, все зависимости устанавливаются автоматически, затем открывается браузер с мастером настройки.

### Linux: `installer/install_linux.sh`

Последовательность:
1. Проверяет root-права (требует `sudo`).
2. Устанавливает Python 3 через `apt`, если отсутствует.
3. Устанавливает Docker CE через официальный репозиторий Docker, если отсутствует; включает daemon через `systemctl`.
4. Добавляет реального пользователя (из `$SUDO_USER`) в группу `docker`.
5. Запускает `packaging/setup.py` от имени реального пользователя (не root).
6. Ждёт готовности мастера (опрашивает `/api/status` до 15 с).
7. Открывает браузер через `xdg-open`.

### Windows: `installer/install_windows.ps1`

Последовательность:
1. Проверяет Python 3 (`python`/`python3`/`py`); если нет — открывает python.org и ждёт.
2. Проверяет `docker version`; если Docker Desktop не запущен — открывает docker.com и ждёт.
3. Запускает `packaging/setup.py` в минимизированном окне.
4. Ждёт готовности мастера (опрашивает `/api/status` до 15 с).
5. Открывает браузер (`Start-Process`).

---

## Итоговое состояние TODO

| Задача | Статус |
|--------|--------|
| SPA routing (catch-all) | ✅ Выполнено |
| Статические ассеты (MIME) | ✅ Выполнено |
| Таблица sessions | ✅ Выполнено |
| Messenger stub ID | ✅ Выполнено (web_core использует RETURNING) |
| Admin panel ссылки + openClientLink() | ✅ Выполнено |
| Блок "Пользователь" в admin удалён | ✅ Выполнено |
| Crash при перезапуске | ⚠️ В Docker решается рестартом контейнера; root cause в gRPC shutdown не устранён |
| Внешняя почта (SMTP) | ⏳ Заглушка (вне scope диплома) |
| Telemost (WebRTC) | ⏳ Заглушка (вне scope диплома) |
| Логи в admin panel | ✅ Вкладка добавлена |
| Создание админа при установке | ✅ setup.py |
| Docker конфликт контейнера | ✅ setup.py |
| MainView.vue emoji | ✅ Заменён на SVG |
| Ярлык на рабочем столе | ⚠️ gio set не работает на Ubuntu 22.04+ |
| **Docker-контейнеризация сервера** | ✅ Dockerfile.server + обновлённый compose |
| **Linux-установщик** | ✅ installer/install_linux.sh |
| **Windows-установщик** | ✅ installer/install_windows.ps1 |
