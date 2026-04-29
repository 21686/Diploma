# План решения текущих проблем с безопасностью

Документ перечисляет обнаруженные в коде проблемы, ранжирует их по критичности и описывает пошаговый план их устранения. Источник анализа — текущее состояние кода в `server/`, `client/`, `sql/`.

---

## Сводная таблица

| #  | Проблема                                                              | Уровень   | Файлы / места                                                        | Срок     |
|----|-----------------------------------------------------------------------|-----------|----------------------------------------------------------------------|----------|
| 1  | Хранение паролей в открытом виде                                      | Critical  | `auth_service.cpp:104-126`, поле `Employees.password_hash`           | 1 спринт |
| 2  | `user_id` берётся из тела/URL запроса, а не из сессии                 | Critical  | `request_router.cpp` (≥30 мест с `req.url_params.get("user_id")`)    | 1 спринт |
| 3  | Отсутствие rate-limiting на `/auth/login`                             | High      | `web_server.cpp:38`, `auth_service.cpp::HandleLogin`                 | 1 спринт |
| 4  | CORS `Access-Control-Allow-Origin: *`                                 | High      | `web_server.cpp:30-34`                                               | 0.5 спринта |
| 5  | Не криптостойкий ГСЧ для токенов сессий                               | High      | `auth_service.cpp:149-160` (`std::mt19937_64`)                       | 0.5 спринта |
| 6  | SQL-запросы строятся конкатенацией строк                              | High      | весь `auth_service.cpp`, `*_service.cpp`                             | 2 спринта |
| 7  | Нет HTTPS / TLS на уровне приложения                                  | High      | `web_server.cpp`, `INSTRUCTION.md`                                   | 1 спринт |
| 8  | Сессионный токен передаётся в query string при скачивании файла       | Medium    | `FileView.vue`, `request_router.cpp::HandleFileDownload`             | 0.5 спринта |
| 9  | Path traversal в загрузке файлов частично закрыт (только filename)    | Medium    | `request_router.cpp::HandleFileUpload` (folder_id не проверяется)    | 0.5 спринта |
| 10 | Сессии не имеют sliding-expiration / revocation per-device            | Medium    | `auth_service.cpp::saveSession`, `ValidateToken`                     | 1 спринт |
| 11 | Учётные данные БД в plain JSON конфиге                                | Medium    | `db_config.json`, `setup.py`                                         | 1 спринт |
| 12 | Логирование email/идентификаторов в продакшене                        | Low       | везде, где `logger->Info("... " + email)`                            | 0.5 спринта |
| 13 | Нет проверки текущего пароля при смене в API (нужно проверить флоу)   | Medium    | `request_router.cpp::HandleProfileChangePassword`                    | 0.5 спринта |
| 14 | Админ-панель `/admin` — нужно убедиться, что она за auth              | Medium    | `server/admin/index.html`, маршрутизация в `web_server.cpp`          | 0.5 спринта |
| 15 | `password_hash` шлют в plain text по HTTP при логине                  | Critical  | связано с #1 и #7                                                    | вместе с #1 |

Уровни:
- **Critical** — даёт полный или частичный обход аутентификации/прав, утечку всех учётных данных.
- **High** — открывает атаки brute-force, MITM, подмену пользователя при определённых условиях.
- **Medium** — повышает поверхность атаки, но не приводит к компрометации напрямую.
- **Low** — гигиенические улучшения (логи, cleanup, hardening).

---

## 1. Хранение паролей в открытом виде (Critical)

### Что сейчас
В таблице `Employees` поле называется `password_hash`, но фактически хранится исходный пароль:
```cpp
// server/web_core/auth_service/auth_service.cpp:121-126
"WHERE email = " + transaction.quote(email) +
" AND password_hash = " + transaction.quote(password) +
```
Комментарий в коде явно говорит: «⚠️ SECURITY: Сравнение паролей в открытом виде — только для разработки».

### План
1. Подключить через vcpkg `libsodium` (содержит `crypto_pwhash_argon2id`).
2. В `auth_service` добавить функции `HashPassword()` и `VerifyPassword()`. Хранить только **argon2id**-хеш.
3. Миграция:
   - Добавить колонку `password_hash_v2 BYTEA` рядом с существующей.
   - При следующем успешном логине пользователя — пересчитать его пароль в argon2id и сохранить в `password_hash_v2`, поле `password_hash` обнулить.
   - После переходного периода (фиксированная дата релиза + 30 дней) удалить старую колонку и сменить логику только на v2.
4. Добавить таблицу `password_reset_tokens` для безопасного восстановления.
5. Сменить смену пароля (`HandleProfileChangePassword`) на: проверка текущего → хеш нового → запись.
6. Добавить минимальную политику паролей (длина ≥ 10, не из топ-1000 утечек) в `validateInput`.

### Связанные изменения
- `sql_generator.cpp` — изменить тип/размер колонки.
- `setup.py` — генерировать seed-пользователей уже с argon2-хешами.
- `INSTRUCTION.md` — описать миграцию.

---

## 2. `user_id` из клиентских данных (Critical)

### Что сейчас
В `request_router.cpp` все хендлеры читают `user_id` из URL/тела запроса и доверяют ему. Например:
```cpp
const auto userIdStr = req.url_params.get("user_id");        // download
if (!body.contains("user_id") || !body.contains("current_password") ...) // change-password
```
Это значит, что любой авторизованный пользователь может подставить чужой `user_id` и:
- скачать чужие файлы (`/files/download?user_id=...`),
- сменить чужой пароль (если знает старый — а его можно не знать, см. #13),
- отправить сообщение от имени другого пользователя.

### План
1. Привести логин-флоу к выдаче токена в `Authorization: Bearer <token>` (уже есть). Запретить query-token.
2. В `RequestRouter` ввести middleware-функцию `requireAuth(req) → (employeeId, error)`, которая:
   - читает заголовок `Authorization`;
   - вызывает `AuthService::ValidateToken`;
   - возвращает реальный `employeeId`.
3. **Везде** в обработчиках убрать `req.url_params.get("user_id")` и `body["user_id"]` — заменить на результат middleware.
4. Если на странице действительно нужен «чужой» идентификатор (например, профиль другого сотрудника), параметр должен называться `target_user_id` и проверяться через ACL.
5. Покрыть критические эндпойнты тестами на CSRF/IDOR (см. Test Plan ниже).

---

## 3. Rate limit для `/auth/login` (High)

### Что сейчас
Эндпойнт логина не ограничен: возможен brute-force подбор паролей.

### План
1. Подключить in-memory rate limiter в `RequestRouter` (token bucket: 5 попыток / IP / 15 минут).
2. Добавить блокировку аккаунта на 15 минут после 10 неудачных попыток (хранить счётчик в `Employees.failed_logins` и `lockout_until`).
3. Логировать события (без пароля): `failed_login(email, ip)`.
4. После HTTPS (#7) — учитывать `X-Forwarded-For` от доверенного reverse proxy.

---

## 4. CORS allow-all (High)

### Что сейчас
```cpp
cors.global().origin("*")
```
Любой сайт может слать запросы от имени аутентифицированного пользователя (если бы мы хранили токен в cookie — критично; в нашем случае токен в заголовке, но всё равно даёт XSS-усиление).

### План
1. Хранить список разрешённых origin в `web_config.json` (`allowed_origins: ["https://pulse.company.ru"]`).
2. Заменить `origin("*")` на whitelist.
3. На dev-сервере — `http://localhost:8000` явно.

---

## 5. Криптостойкость токенов (High)

### Что сейчас
```cpp
std::mt19937_64 gen(rd());
std::uniform_int_distribution<uint64_t> dist;
```
`mt19937` — не криптостойкий ГСЧ. По 256 битам выхода восстанавливается состояние и предсказываются последующие токены.

### План
1. Использовать `randombytes_buf` из libsodium (256 бит → hex).
2. Альтернатива: читать из `/dev/urandom` напрямую (Linux) — тоже OK, но libsodium кросс-платформенный.

---

## 6. SQL-инъекции через конкатенацию (High)

### Что сейчас
Все запросы строятся конкатенацией строк с `transaction.quote()`. `quote()` экранирует значения, но это менее надёжно, чем prepared statements: при ошибке программиста (забыл `quote`) — мгновенный SQL-injection.

Пример риска: где-то значение из тела запроса может попасть в запрос без `quote`.

### План
1. Перейти на `pqxx::work::exec_params(..., values...)` для всех новых запросов.
2. Постепенно мигрировать существующие запросы (по сервису). Приоритет:
   - `auth_service` (входная точка),
   - `messenger_service`, `mail_service`, `file_manager_service`,
   - остальные.
3. Включить статический анализ (clang-tidy + custom checker), запрещающий конкатенацию `+ tx.quote(`.

---

## 7. HTTPS / TLS (High)

### Что сейчас
Сервер слушает `http://...:50501`. Логин и токены ходят в открытом виде по сети.

### План
1. На production деплое — поднять Nginx как reverse proxy с Let's Encrypt (это уже описано в `INSTRUCTION.md` — нужно сделать обязательным).
2. В `install.sh` добавить флаг `--with-https` и автоматическую генерацию certbot-конфига.
3. На уровне HTTP-клиента (`client/api.js`) запретить `http://` в production-сборке (только если URL начинается с `https://` или хост = `localhost`).
4. Добавить заголовки безопасности: `Strict-Transport-Security`, `X-Content-Type-Options: nosniff`, `Referrer-Policy: same-origin`.

---

## 8. Токены и идентификаторы в URL (Medium)

### Что сейчас
`GET /api/v1/files/download?file_id=42&user_id=7` — `user_id` (а в некоторых местах и токен) попадают в логи nginx, кэш браузера, Referer.

### План
1. Удалить `user_id` из всех GET-эндпойнтов (см. #2 — он вычисляется из токена).
2. Скачивание файла:
   - токен в `Authorization`;
   - `file_id` остаётся в URL (это идентификатор ресурса, а не секрет).
3. Логи nginx настроить с маской `?user_id=*` на переходный период.

---

## 9. Path traversal и владение папкой (Medium)

### Что сейчас
В `HandleFileUpload`:
```cpp
std::string relPath = std::to_string(folderId) + "/" + fileName;
```
`fileName` уже очищен от `../`. Но `folderId` — клиентский, и нет проверки, что текущий пользователь имеет доступ к этой папке.

### План
1. Перед записью файла в `HandleFileUpload` проверять через `FileManagerService::CheckFolderAccess(folderId, userId)`.
2. Аналогично для скачивания — `CheckFileAccess(fileId, userId)`.
3. `fileName` дополнительно валидировать regex `[^/\\:*?"<>|]{1,255}`.

---

## 10. Управление сессиями (Medium)

### Что сейчас
- Один токен живёт 24 часа.
- Нет revocation (logout удаляет только токен пользователя — OK).
- Нет sliding-expiration.
- Несколько устройств — все используют разные токены, но не различимы.

### План
1. Добавить колонки `device_label`, `last_used_at` в `sessions`.
2. Реализовать sliding-expiration: при активности продлевать `expires_at` на 24 ч (но не более 30 дней с момента создания).
3. В Profile показать список активных сессий и кнопку «Выйти со всех устройств».
4. Стрелка к #1: обнулять все сессии при смене пароля.

---

## 11. Секреты в plain JSON (Medium)

### Что сейчас
`db_config.json` содержит пароль БД в открытом виде. Любой имеющий доступ к ФС сервера читает его.

### План
1. Файл `db_config.json` — `chmod 600`, владелец — пользователь сервиса.
2. Поддержать чтение значений из переменных окружения как fallback (`PULSE_DB_PASSWORD`).
3. На production использовать секретное хранилище (Docker secrets / systemd `LoadCredential`).

---

## 12. Логирование чувствительных данных (Low)

### Что сейчас
```cpp
logger->Info("Auth success for: " + email + " (id=...)");
```
Email в логах — PII. По GDPR/152-ФЗ при инциденте это утечка.

### План
1. В production-профиле логгера маскировать email (`a***@company.ru`).
2. Никогда не логировать пароль/токен/payload писем.
3. Аудит-лог (отдельная таблица `audit_log`) — только для инфраструктурных событий, доступ только админам.

---

## 13. Смена пароля без проверки текущего (Medium — нужна проверка)

### Что сейчас (нужно подтвердить чтением)
`HandleProfileChangePassword` принимает `user_id` (см. #2) и `current_password`/`new_password`. Если `user_id` берётся из тела — пользователь A может сменить пароль пользователю B, зная пароль A (что бессмысленно), но если current_password не сравнивается с текущим — всё ещё хуже.

### План
1. Привязать `user_id` к токену (#2).
2. Сравнивать `current_password` через `VerifyPassword(currentPassword, storedHash)`.
3. После смены — инвалидировать все сессии (см. #10).

---

## 14. Админ-панель (Medium)

### Что сейчас
`/admin` отдаёт статический HTML. Нужно убедиться, что доступ к нему и к административным API защищён.

### План
1. Все маршруты `/api/v1/admin/*` должны требовать `AdminSession` (отдельный middleware).
2. Сам `/admin/index.html` можно отдавать без auth, но любой запрос с него — только с админ-токеном.
3. Добавить 2FA для админа (TOTP).

---

## 15. Plain-text пароль в трафике (Critical, связан с #1 и #7)

Пока пароли передаются в `POST /auth/login` в JSON по HTTP, любой sniffer в локальной сети получает их. Закрывается включением HTTPS (#7) и, в идеале, переходом на SRP/OPAQUE для login (опционально, после core-фиксов).

---

## ✅ Отчёт по выполненным Critical-задачам (2026-04-28)

### Краткий план

В рамках текущего спринта закрыты Critical-задачи #1 и #2. #15 (plain-text в трафике) — инфраструктурная задача, зависит от #7 (HTTPS), оставлена на следующий спринт.

| #  | Статус | Подход |
|----|--------|--------|
| 1  | ✅ Done | PBKDF2-SHA256 (OpenSSL), 100k итераций, 16-байтовая соль; auto-upgrade при первом успешном логине |
| 2  | ✅ Done | `RequestRouter::requireAuth` — middleware-метод, выводящий `employee_id` из `Authorization: Bearer <token>`; все client-side `user_id` / `creator_id` / `sender_id` удалены |
| 15 | ⏳ Deferred | Зависит от #7 (HTTPS), будет закрыто вместе с ним |

---

### #1. Хранение паролей в открытом виде — детали реализации

**Подход:** PBKDF2-SHA256 через OpenSSL (`PKCS5_PBKDF2_HMAC`). Не argon2, потому что argon2 в OpenSSL появился только с 3.2 и потребовал бы новый vcpkg-port, тогда как `libssl-dev` уже стоит как системная зависимость и линкуется через `OpenSSL::Crypto`.

**Формат хранения:**

```
pbkdf2_sha256$100000$<salt_hex>$<hash_hex>
```

Алгоритм / число итераций / соль закодированы в самой строке — это позволяет в будущем менять параметры без миграции БД.

**Изменённые файлы:**

1. [CMakeLists.txt](../CMakeLists.txt) — добавлены `find_package(OpenSSL REQUIRED)`, `OpenSSL::Crypto` в `target_link_libraries`, `password_hasher.cpp` в исходники.
2. [server/web_core/auth_service/password_hasher.hpp](../server/web_core/auth_service/password_hasher.hpp) и [password_hasher.cpp](../server/web_core/auth_service/password_hasher.cpp) — новый класс `PasswordHasher` со статическими методами:
   - `Hash(plain) → tuple<string, error>` — PBKDF2 + случайная соль (`RAND_bytes`).
   - `Verify(plain, stored) → bool` — поддерживает оба формата (PBKDF2 и legacy plaintext) для миграции; константное сравнение через xor-аккумулятор.
   - `IsHashed(stored) → bool` — детектор формата по префиксу `pbkdf2_sha256$`.
3. [server/web_core/auth_service/auth_service.cpp::verifyCredentials](../server/web_core/auth_service/auth_service.cpp) — теперь:
   - Подгружает запись по email (без сравнения пароля в SQL).
   - Сверяет пароль через `PasswordHasher::Verify`.
   - **Auto-upgrade:** если стора plaintext, после успешной проверки пересчитывает в PBKDF2 и обновляет `password_hash` в той же транзакции. Лог: `Upgraded legacy password to PBKDF2 for employee_id=...`.
4. [server/web_core/services/profile_service/profile_service.cpp](../server/web_core/services/profile_service/profile_service.cpp) — три точки записи:
   - `ChangePassword` — verify через PBKDF2, новый пароль сразу хешируется.
   - `CreateEmployee` — `Hash(data.password)` перед `INSERT`.
   - `UpdateEmployee` — `Hash(data.password)` если поле передано.
5. [server/web_core/file_manager_service/file_manager_service.cpp::AdminLogin](../server/web_core/file_manager_service/file_manager_service.cpp) — аналогичная схема для таблицы `Admins` (тоже хранила plaintext): подгрузка по email, `Verify`, auto-upgrade.

**Миграция:** ничего вручную делать не нужно. При первом успешном логине каждого пользователя/админа его plaintext-пароль автоматически переписывается в PBKDF2. Через 30 дней после релиза можно добавить миграцию, удаляющую все ещё непереведённые записи (force-reset через email).

**Не поломалось:**
- Колонка `Employees.password_hash` имеет тип `TEXT` (без ограничения длины) — PBKDF2-строка ~110 символов, помещается.
- Seed-данные в [sql_generator.cpp](../server/core/installation/sql_generator.cpp) по-прежнему используют JSON-поле `password_hash` с plaintext — оно подхватится auto-upgrade при первом логине seed-пользователя.

---

### #2. `user_id` из клиентских данных — детали реализации

**Подход:** введён единый middleware-метод `RequestRouter::requireAuth(req) → tuple<int32_t, error>`, который:
1. Читает заголовок `Authorization: Bearer <token>`.
2. Валидирует токен через `AuthService::ValidateToken` (под капотом — SQL по таблице `sessions` с проверкой `expires_at > NOW()` и `e.status = 'работает'`).
3. Возвращает `employee_id` из БД.

Если токен отсутствует или невалидный — handler сразу отдаёт `401 Unauthorized`.

**Что заменено:**

Все хендлеры в [request_router.cpp](../server/web_core/request_router/request_router.cpp), которые читали `user_id` из URL (`req.url_params.get("user_id")`), тела (`body["user_id"]` / `jsonBody["user_id"]`) или multipart-формы (`mp.get_part_by_name("user_id")`), теперь берут `userId` исключительно из `requireAuth(req)`.

**Полный список затронутых хендлеров (≈37 точек):**

| Группа | Хендлеры |
|--------|----------|
| Profile | `HandleProfileRequest`, `HandleProfileChangePassword`, `HandleProfileUploadAvatar` |
| Messenger | `HandleMessengerSend` (sender_id из auth), `HandleMessengerListChats`, `HandleMessengerCreateChat` (creator_id), `HandleMessengerEdit` |
| Mail | `HandleMailSend` (sender_id из auth), `HandleMailList`, `HandleMailGetFolders`, `HandleMailCreateFolder` |
| Files | `HandleFileUpload`, `HandleFileDownload`, `HandleFileFolders`, `HandleFileContents`, `HandleFileDelete`, `HandleAttachmentUpload` |
| Boards | `HandleBoardGetBoards`, `HandleBoardGetBoard`, `HandleBoardCreate` (creator_id), `HandleBoardUpdate`, `HandleBoardDelete`, `HandleColumnCreate`, `HandleColumnUpdate`, `HandleColumnDelete`, `HandleCardCreate` (creator_id), `HandleCardUpdate`, `HandleCardMove`, `HandleCardDelete`, `HandleCardGetDetails`, `HandleCardAddChecklistItem`, `HandleCardUpdateChecklistItem`, `HandleCardDeleteChecklistItem`, `HandleCardAddComment`, `HandleCardUpdateComment` |
| Calendar | `HandleCalendarCreateEvent`, `HandleCalendarGetEvents`, `HandleCalendarUpcoming`, `HandleCalendarMarkRead`, `HandleCalendarDeleteEvent`, `HandleCalendarDeptHead` |
| TeleMost | `HandleTeleMostCreateRoom`, `HandleTeleMostJoinRoom`, `HandleTeleMostGetSignals`, `HandleTeleMostCloseRoom` |

**Спецслучаи (не trivial замена):**

- **`HandleMessengerSend` / `HandleMailSend`:** body всё ещё содержит другие данные (chat_id, receiver и т.п.), но поле `sender_id` теперь **перезаписывается** значением из `requireAuth` перед передачей в gRPC-сервис: `jsonBody["sender_id"] = authedUserId`. Это блокирует отправку сообщений/писем от чужого имени, даже если клиент пытается подменить `sender_id` в JSON.
- **`HandleMessengerCreateChat` / `HandleBoardCreate` / `HandleCardCreate`:** поле `creator_id` тоже больше не читается из тела — берётся из `requireAuth`.
- **Multipart-хендлеры** (`HandleFileUpload`, `HandleAttachmentUpload`, `HandleProfileUploadAvatar`): часть `user_id` из multipart-формы удалена; userId теперь только из заголовка `Authorization`.

**Что не трогалось:**

- Поля, ссылающиеся на **другого** пользователя (`callee_id`, `to_user_id`, `assignee_id`, `member_ids[]`, `admin_ids[]`, `receiver_email`) — это ACL-цели операции, а не идентификатор инициатора. Они проверяются на уровне gRPC-сервисов.
- `/api/v1/admin/*` — у админки своя система токенов (`AdminSessions`), `requireAuth` к ней не применяется (не наша задача).

---

### Тестирование (что нужно прогнать вручную)

1. **Логин со старым plaintext-паролем** → должен пройти, в логах должна появиться строка `Upgraded legacy password to PBKDF2`. Повторный логин — пароль уже PBKDF2.
2. **Логин с неверным паролем** → 401, в БД ничего не меняется.
3. **Смена пароля через UI** → новый пароль в БД хранится в формате PBKDF2.
4. **Создание сотрудника админом** → `Employees.password_hash` сразу в формате PBKDF2.
5. **Запрос с просроченным токеном** к любому защищённому endpoint → 401 (раньше многие из них принимали `user_id=N` без проверки токена).
6. **Попытка IDOR**: `GET /api/v1/files/download?file_id=42` с токеном пользователя A — должен вернуть 403/404, если файл принадлежит B (валидируется в `fileManagerService->GetFileInfo`, который теперь получает реальный userId из токена, а не из URL).
7. **Попытка отправки письма от чужого имени**: `POST /api/v1/mail/send` с `sender_id` другого пользователя в теле — `sender_id` будет перезаписан на authed userId.

---

### Что осталось (не Critical, но связанное)

- #15 (plaintext в трафике): требует #7 (HTTPS на Nginx). Готов к включению — нужен только TLS-терминатор перед Crow.
- #5 (mt19937 в `generateToken`): не критично, но в файле `auth_service.cpp` уже есть OpenSSL — можно заменить на `RAND_bytes` за 5 минут в следующем спринте.
- Логи всё ещё содержат email и employee_id (#12) — низкий приоритет.

---

## Дорожная карта (предлагаемые спринты)

### Спринт 1 — критичное (2 недели)
- [ ] #1: Argon2id, миграция паролей.
- [ ] #2: middleware `requireAuth`, удалить client-side `user_id`.
- [ ] #15 (через #7): HTTPS на production.

### Спринт 2 — поверхность атаки (2 недели)
- [ ] #3: rate limiter.
- [ ] #4: CORS whitelist.
- [ ] #5: libsodium для токенов.
- [ ] #8: убрать `user_id` из query.
- [ ] #11: chmod + env vars.

### Спринт 3 — устойчивость (3 недели)
- [ ] #6: prepared statements (по сервисам).
- [ ] #9: проверка владения папкой.
- [ ] #10: sliding sessions, revocation, list.
- [ ] #13: смена пароля + revoke сессий.
- [ ] #14: 2FA админа.

### Continuous
- [ ] #12: маскирование логов.
- [ ] Pen-test после спринта 3.

---

## Test Plan

Для каждой задачи добавить:
1. **Unit-тесты** на хелперы (`HashPassword`/`VerifyPassword`, `ValidateToken`, `requireAuth`).
2. **Интеграционные тесты** (на curl-сценариях):
   - `IDOR-tests/`: попытка скачать чужой файл (должен быть 403).
   - `auth-tests/`: 6-я попытка логина за минуту → 429.
   - `csrf-tests/`: запрос с `Origin: evil.example.com` → 403.
3. **Регрессия**: при каждом релизе — полный прогон.

---

## Чеклист deploy

После выполнения каждого пункта:
- [ ] Обновлена `docs/SECURITY_PLAN.md` (статус задачи).
- [ ] Обновлены `INSTRUCTION.md` и `V2.0.md` (если изменился deploy).
- [ ] Скрипты миграции БД положены в `sql/migrations/<дата>_<задача>.sql`.
- [ ] Релиз помечен тегом `vX.Y-security-N`.
