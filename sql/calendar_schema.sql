-- ═══════════════════════════════════════════════════════════════════════════
-- Calendar Service — Database Schema
-- Добавить в существующую схему базы данных
--
-- Зависимости (должны уже существовать):
--   Employees(employee_id)
--   Departments(department_id)
--   EmployeeDepartments(employee_id, department_id)
-- ═══════════════════════════════════════════════════════════════════════════

-- ── Колонка head_id в таблице Departments ────────────────────────────────────
-- Используется сервисом IsUserDepartmentHead для определения,
-- является ли пользователь руководителем отдела.
-- Значение NULL — у отдела нет назначенного руководителя.
-- Заполняется при установке через install_config.json (поле "head").

ALTER TABLE Departments
    ADD COLUMN IF NOT EXISTS head_id INTEGER
        REFERENCES Employees(employee_id)
        ON DELETE SET NULL;

COMMENT ON COLUMN Departments.head_id
    IS 'ID сотрудника-руководителя отдела. NULL — не назначен.';

-- Индекс для быстрого поиска отдела по руководителю
-- (запрос: SELECT department_id FROM Departments WHERE head_id = $1)
CREATE INDEX IF NOT EXISTS idx_departments_head
    ON Departments(head_id)
    WHERE head_id IS NOT NULL;

-- ── Таблица событий календаря ─────────────────────────────────────────────────
-- event_date — дата события в формате Unix timestamp (секунды).
--              Хранится как BIGINT для совместимости с клиентом (JS Date / 1000).
-- event_time — время в формате "HH:MM" (строка, до 8 символов).
-- department_id = 0  — личное событие, видно только создателю.
-- department_id > 0  — событие для отдела, видно всем участникам отдела.
--                      Значение соответствует Departments.department_id.
-- is_read     — флаг прочтения. Используется колокольчиком уведомлений
--               в боковом меню (показывает красную точку если есть непрочитанные).

CREATE TABLE IF NOT EXISTS EventCalendar (
    event_id      BIGSERIAL    PRIMARY KEY,
    user_id       INTEGER      NOT NULL,
    title         VARCHAR(500) NOT NULL,
    event_date    BIGINT       NOT NULL,
    event_time    VARCHAR(8)   NOT NULL DEFAULT '00:00',
    department_id INTEGER      NOT NULL DEFAULT 0,
    is_read       BOOLEAN      NOT NULL DEFAULT FALSE,
    created_at    BIGINT       NOT NULL,

    CONSTRAINT fk_eventcalendar_user
        FOREIGN KEY (user_id)
        REFERENCES Employees(employee_id)
        ON DELETE CASCADE
);

COMMENT ON TABLE EventCalendar
    IS 'События календаря. department_id=0 — личное; >0 — для всего отдела.';

COMMENT ON COLUMN EventCalendar.event_date
    IS 'Дата события: Unix timestamp (секунды). Клиент передаёт начало дня по UTC.';

COMMENT ON COLUMN EventCalendar.event_time
    IS 'Время события в формате HH:MM.';

COMMENT ON COLUMN EventCalendar.department_id
    IS '0 = личное событие; >0 = видно всем участникам Departments(department_id).';

COMMENT ON COLUMN EventCalendar.is_read
    IS 'FALSE = непрочитанное; отображается красной точкой на колокольчике в сайдбаре.';

-- ── Индексы ───────────────────────────────────────────────────────────────────

-- Запрос GetEvents / GetUpcomingEvents: WHERE event_date >= $1 AND event_date <= $2
-- и дополнительно user_id = $3 или department_id = ANY(...)
CREATE INDEX IF NOT EXISTS idx_eventcalendar_date
    ON EventCalendar(event_date);

-- Запрос GetEvents для личных событий: WHERE user_id = $1
CREATE INDEX IF NOT EXISTS idx_eventcalendar_user
    ON EventCalendar(user_id);

-- Запрос GetEvents для событий отдела: WHERE department_id = ANY(...)
-- Частичный индекс — только строки с реальным отделом (исключает личные события)
CREATE INDEX IF NOT EXISTS idx_eventcalendar_dept
    ON EventCalendar(department_id)
    WHERE department_id > 0;

-- Составной индекс для выборки по дате + пользователю (самый частый запрос)
CREATE INDEX IF NOT EXISTS idx_eventcalendar_user_date
    ON EventCalendar(user_id, event_date);

-- Запрос MarkEventRead: UPDATE ... WHERE event_id = $1 AND (user_id = $2 OR ...)
-- event_id уже покрыт первичным ключом.

-- ── Права доступа ─────────────────────────────────────────────────────────────
-- Выдать права пользователю 'admin', от имени которого работает backend.

GRANT SELECT, INSERT, UPDATE, DELETE
    ON EventCalendar TO admin;

GRANT USAGE, SELECT
    ON SEQUENCE eventcalendar_event_id_seq TO admin;

-- Также нужны права на чтение Departments (для IsUserDepartmentHead)
-- и EmployeeDepartments (для фильтрации событий отдела).
-- Обычно уже выданы при первоначальной установке, но на всякий случай:
GRANT SELECT ON Departments        TO admin;
GRANT SELECT ON EmployeeDepartments TO admin;
