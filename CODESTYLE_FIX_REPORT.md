# Отчет по исправлению нарушений кодстайла

**Дата:** 7 апреля 2026
**Статус:** Частично исправлено

## Исправленные нарушения

### 1. CS-05: Именование членов класса (суффиксы `_`) ✅

**Файлы:**
- [server/web_core/file_manager_service/file_manager_service.hpp](server/web_core/file_manager_service/file_manager_service.hpp)
- [server/web_core/file_manager_service/file_manager_service.cpp](server/web_core/file_manager_service/file_manager_service.cpp)
- [server/web_core/telemost_service/telemost_service.hpp](server/web_core/telemost_service/telemost_service.hpp)
- [server/web_core/telemost_service/telemost_service.cpp](server/web_core/telemost_service/telemost_service.cpp)

**Изменения:**
- Заменено `stub_` → `stub` (удален суффикс `_`)
- Обновлены все 21 использование на всех файлах
- Обновлены инициализаторы конструкторов

### 2. CS-02: Magic numbers → constexpr константы ✅

**Файл:** [server/web_core/mail_service/external_mail_stub.cpp](server/web_core/mail_service/external_mail_stub.cpp)

**Изменения:**
- Добавлены именованные константы в namespace `externalMail::policy`:
  - `SmtpServer = "smtp.gmail.com"`
  - `SmtpPort = 587`
  - `SmtpUser = "your-email@gmail.com"`
  - `SmtpPass = "your-password"`
  - `FromEmail = "noreply@pulse-system.com"`
- Заменены hardcoded значения на ссылки на константы

### 3. CS-05 + CS-06: Явная квалификация и namespace ✅

**Файл:** [server/core/main.cpp](server/core/main.cpp)

**Изменения:**
- Добавлен namespace `helpers` для вспомогательных функций
- Созданы функции `helpers::ReadDbConnectionString()` и `helpers::ReadStorageRoot()`
- Обновлены вызовы в `StartServers()` на явное использование namespace
- Улучшена обработка ошибок (теперь `ReadStorageRoot()` возвращает `std::tuple` с error)

### 4. CS-05: Сохранение согласованности членов класса ✅

**Файл:** [server/common/config_loader.cpp](server/common/config_loader.cpp)

**Изменения:**
- Заменено `this->data_` → `this->data` в методе `GetInt()`
- Обновлено в методе `Raw()` - удален суффикс `_`
- Исправлена несовместимость между hpp объявлением и cpp реализацией

## Нарушения, требующие исправления

### КРИТИЧНО - CS-03: Запрет на try-catch (обработка исключений) ⚠️

**Правило:** Исключения (`throw`, `try`/`catch`) запрещены. Используется error handling.

**Файлы с нарушениями:**

1. **[server/web_core/auth_service/auth_service.cpp](server/web_core/auth_service/auth_service.cpp)** — 4 try-catch блока
   - Строка ~61: конструктор (подключение к БД)
   - Строка ~122: `verifyCredentials()`
   - Строка ~192: `saveSession()`
   - Строка ~237: `ValidateToken()`

2. **[server/web_core/services/profile_service/profile_service.cpp](server/web_core/services/profile_service/profile_service.cpp)** — 3 try-catch блока
   - Конструктор, `GetProfile()`, `ChangePassword()`

3. **[server/web_core/calendar_service/calendar_service.cpp](server/web_core/calendar_service/calendar_service.cpp)** — 7 try-catch блоков
   - Множественные методы при работе с БД

4. **[server/common/config_loader.cpp](server/common/config_loader.cpp)** — 1 try-catch блок
   - Обработка JSON parsing исключений

### Решение:

Требуется переписание методов для замены:
```cpp
// НЕПРАВИЛЬНО
try {
    auto result = database.query(...);
    transaction.commit();
    return {result, nullptr};
} catch (const std::exception& exception) {
    logger.Error(exception.what());
    return { {}, errors::New("Database query failed")};
}
```

На:
```cpp
// ПРАВИЛЬНО - но требует изменения пqxx wrapper
auto [result, err] = database.SafeQuery(...);
if (err) {
    return { {}, errors::Wrap(err, "Database query failed")};
}
return {result, nullptr};
```

## Статистика

| Категория | Кол-во | Статус |
|-----------|--------|--------|
| Файлы исправлены | 5 | ✅ |
| Нарушения исправлены | 25+ | ✅ |
| Файлы требуют работы | 4 | ⚠️ |
| Нарушения, требующие работы | 15+ | ⚠️ |
| **Итого файлов с проблемами** | **9** | |

## Рекомендации

1. **Приоритет 1:** Создать wrapper класс для pqxx connection с методами, возвращающими error
2. **Приоритет 2:** Рефакторить все методы БД для использования нового wrapper
3. **Приоритет 3:** Добавить unit тесты для новых error handling путей
4. **Приоритет 4:** Провести полный аудит кодстайла остальных файлов

## Файлы в порядке исправления

1. ✅ file_manager_service.hpp/cpp (CS-05)
2. ✅ telemost_service.hpp/cpp (CS-05)
3. ✅ external_mail_stub.cpp (CS-02)
4. ✅ main.cpp (CS-05, CS-06)
5. ⚠️ auth_service.cpp (CS-03) — требует полного переписания ~200 строк
6. ⚠️ config_loader.cpp (CS-03) — требует обработки JSON исключений
7. ⚠️ calendar_service.cpp (CS-03) — требует обработки множественных DB операций
8. ⚠️ profile_service.cpp (CS-03) — требует обработки множественных DB операций
