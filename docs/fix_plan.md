# Bug Fix Context — 2026-04-09

## Stack
- Frontend: Vue 3 (Composition API), `client/src/views/`
- Backend: C++17, Crow HTTP, gRPC, pqxx — `server/web_core/`
- Admin panel: static HTML served from `admin/index.html` (relative to binary CWD)

## Architecture (layer)
HTTP → RequestRouter → ProfileService / gRPC-Service → PostgreSQL

## CODESTYLE key rules
- `const auto`, `auto`, `this->`, `errors::New("Capital...")`, `std::tuple`, no exceptions in C++
- Curly braces always; no magic numbers (use `namespace policy`)
- Vue: Composition API, `ref()`, no emojis

---

## Bug 1 — Chat: "общий чат не отображается" + "нет связи"

### Root cause
`loadChats()` calls `GET /api/v1/messenger/chats?user_id=X`.
`submitNewChat()` calls `POST /api/v1/messenger/chats/create`.
These endpoints were added to SOURCE CODE but deployed server binary is OLD.
After C++ server rebuild these will work.

### Already fixed (previous session)
- `ProfileService::ListUserChats` + `CreateChat` added in profile_service.cpp/.hpp
- `HandleMessengerListChats` + `HandleMessengerCreateChat` in request_router.cpp/.hpp
- Routes in web_server.cpp
- `MessengerView.vue` updated with dynamic chat loading

### Nothing to change in code — requires rebuild on server.

---

## Bug 2 — Messenger history 400: `contact_id` param

### Root cause
`TelemostView.vue` → `sendCallInvite()` (line ~701):
```
GET /api/v1/messenger/history?user_id=2&contact_id=1&limit=1
```
Backend expects `chat_id`, not `contact_id` → 400 Bad Request.
Also `sender_id`/`receiver_id` in sendMessage are not valid proto fields.

### Fix
Remove `sendCallInvite()` entirely — `sendCallNotification()` already handles 
notification via `/api/v1/telemost/notify`. The messenger invite is redundant and broken.

---

## Bug 3 — Telemost 503 on all endpoints

### Root cause
`teleMostService == nullptr` in RequestRouter because deployed server's
`grpc_config.json` lacks `"telemost_grpc_address": "localhost:50507"`.

### Fix
1. Verify `dist/pulse-installer/pulse/grpc_config.json` has the key (it does per previous session)
2. The HandleTeleMost* handlers currently return 503 if service is null.
   Make them return a user-friendly error JSON body instead of bare 503.
3. User must manually add `telemost_grpc_address` to server config.

Note: 404 on `/api/v1/telemost/notify` = OLD binary deployed. After rebuild it appears.

---

## Bug 4 — Admin panel: "buttons not showing"

### Root cause analysis
Both `server/admin/index.html` and `dist/pulse-installer/pulse/admin/index.html`
ALREADY have edit/delete employee buttons AND create-department button in HTML.

Possible reasons buttons don't show:
A) `loadEmployeesList()` returns "Ошибка загрузки" (API fails) — buttons never render
B) `HandleAdminGetEmployees` returns wrong JSON format → table shows "Нет сотрудников"
C) Deployed HTML is old (git changes not committed → git pull gets old file)

### What to check
- `HandleAdminGetEmployees` response format vs what `loadEmployeesList()` expects
- The `employees` key must exist in response: `{"employees": [...]}`
- Each employee needs: `employee_id`, `full_name`, `email`, `position`, `status`

### Fix
Check `HandleAdminGetEmployees` implementation for correct field names.
Also fix the `openEditDeptModal` onclick which has a double JSON.stringify bug
that can break the onclick attribute when department has members.

---

## Files modified this session
- `client/src/views/MessengerView.vue` — dynamic chat loading, create-chat modal
- `server/web_core/services/profile_service/profile_service.hpp/.cpp` — ListUserChats, CreateChat
- `server/web_core/request_router/request_router.hpp/.cpp` — new handlers
- `server/web_core/web_server/web_server.cpp` — new routes
- `dist/pulse-installer/pulse/install_config.json` — removed duplicate chats

## Files to fix NOW
- `client/src/views/TelemostView.vue` — remove broken `sendCallInvite`
- `server/admin/index.html` — fix `openEditDeptModal` onclick bug, verify format
- `dist/pulse-installer/pulse/admin/index.html` — sync with server/admin/index.html
