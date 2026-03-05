-- ═══════════════════════════════════════════════════════════════════════════
-- File Server — Database Schema
-- Применить к существующей базе данных:
--   psql -U admin -d corporate_system -f sql/file_server_schema.sql
-- ═══════════════════════════════════════════════════════════════════════════

-- ── Администраторы файлового сервера ────────────────────────────────────────

CREATE TABLE IF NOT EXISTS Admins (
    admin_id      SERIAL       PRIMARY KEY,
    full_name     VARCHAR(255) NOT NULL,
    email         VARCHAR(255) NOT NULL UNIQUE,
    password_hash TEXT         NOT NULL,
    created_at    TIMESTAMP    DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX IF NOT EXISTS idx_admins_email ON Admins(email);

-- ── Сессии администраторов ───────────────────────────────────────────────────

CREATE TABLE IF NOT EXISTS AdminSessions (
    session_id BIGSERIAL    PRIMARY KEY,
    admin_id   INT          NOT NULL,
    token      VARCHAR(128) NOT NULL UNIQUE,
    created_at TIMESTAMP    DEFAULT CURRENT_TIMESTAMP,
    expires_at TIMESTAMP    NOT NULL,

    CONSTRAINT fk_admin_session
        FOREIGN KEY (admin_id)
        REFERENCES Admins(admin_id)
        ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_admin_sessions_token ON AdminSessions(token);

-- ── Папки файлового сервера ──────────────────────────────────────────────────
-- parent_id NULL → корневая папка
-- allowed_employee_ids = '[]' при is_shared = TRUE означает доступ всем
-- allowed_employee_ids = '[1,3,5]' при is_shared = FALSE — только этим сотрудникам

CREATE TABLE IF NOT EXISTS FileServerFolders (
    folder_id            BIGSERIAL     PRIMARY KEY,
    name                 VARCHAR(255)  NOT NULL,
    parent_id            BIGINT        REFERENCES FileServerFolders(folder_id)
                                       ON DELETE CASCADE,
    fs_path              VARCHAR(1024) NOT NULL,
    allowed_employee_ids JSONB         NOT NULL DEFAULT '[]',
    is_shared            BOOLEAN       NOT NULL DEFAULT FALSE,
    created_at           TIMESTAMP     DEFAULT CURRENT_TIMESTAMP,
    updated_at           TIMESTAMP     DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX IF NOT EXISTS idx_fsfolders_parent   ON FileServerFolders(parent_id);
CREATE INDEX IF NOT EXISTS idx_fsfolders_shared   ON FileServerFolders(is_shared);
CREATE INDEX IF NOT EXISTS idx_fsfolders_allowed  ON FileServerFolders USING GIN (allowed_employee_ids);

-- ── Файлы ─────────────────────────────────────────────────────────────────────
-- fs_path — путь к файлу относительно корня хранилища (storage_root)

CREATE TABLE IF NOT EXISTS FileServerFiles (
    file_id     BIGSERIAL     PRIMARY KEY,
    folder_id   BIGINT        NOT NULL,
    name        VARCHAR(255)  NOT NULL,
    fs_path     VARCHAR(1024) NOT NULL,
    size_bytes  BIGINT        NOT NULL DEFAULT 0,
    uploaded_by INT           NOT NULL,
    uploaded_at TIMESTAMP     DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_fsfile_folder
        FOREIGN KEY (folder_id)
        REFERENCES FileServerFolders(folder_id)
        ON DELETE CASCADE,

    CONSTRAINT fk_fsfile_uploader
        FOREIGN KEY (uploaded_by)
        REFERENCES Employees(employee_id)
        ON DELETE RESTRICT
);

CREATE INDEX IF NOT EXISTS idx_fsfiles_folder    ON FileServerFiles(folder_id);
CREATE INDEX IF NOT EXISTS idx_fsfiles_uploader  ON FileServerFiles(uploaded_by);

-- ── Журнал действий пользователей ────────────────────────────────────────────
-- action: 'upload' | 'download' | 'delete'

CREATE TABLE IF NOT EXISTS FileServerAuditLog (
    log_id       BIGSERIAL    PRIMARY KEY,
    employee_id  INT          NOT NULL,
    action       VARCHAR(50)  NOT NULL,
    file_id      BIGINT,
    folder_id    BIGINT,
    file_name    VARCHAR(255) NOT NULL DEFAULT '',
    performed_at TIMESTAMP    DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX IF NOT EXISTS idx_fsaudit_employee ON FileServerAuditLog(employee_id);
CREATE INDEX IF NOT EXISTS idx_fsaudit_time     ON FileServerAuditLog(performed_at DESC);

-- ── Журнал действий администраторов ──────────────────────────────────────────
-- action: 'create_folder' | 'edit_folder' | 'delete_folder'

CREATE TABLE IF NOT EXISTS AdminAuditLog (
    log_id       BIGSERIAL    PRIMARY KEY,
    admin_id     INT          NOT NULL,
    action       VARCHAR(50)  NOT NULL,
    folder_id    BIGINT,
    details      TEXT         NOT NULL DEFAULT '',
    performed_at TIMESTAMP    DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_adminaudit_admin
        FOREIGN KEY (admin_id)
        REFERENCES Admins(admin_id)
        ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_adminaudit_admin ON AdminAuditLog(admin_id);
CREATE INDEX IF NOT EXISTS idx_adminaudit_time  ON AdminAuditLog(performed_at DESC);

-- ── Права на таблицы ─────────────────────────────────────────────────────────

GRANT ALL PRIVILEGES ON ALL TABLES IN SCHEMA public TO admin;
GRANT ALL PRIVILEGES ON ALL SEQUENCES IN SCHEMA public TO admin;

-- ── Пример первоначального администратора ────────────────────────────────────
-- Раскомментируйте и замените пароль (в production хранить хэш bcrypt/argon2)
--
-- INSERT INTO Admins (full_name, email, password_hash)
-- VALUES ('Системный администратор', 'admin@pulse.local', 'ЗАМЕНИТЕ_НА_ХЭШ')
-- ON CONFLICT (email) DO NOTHING;

-- ═══════════════════════════════════════════════════════════════════════════
-- Начальные данные файлового сервера
-- Очищает таблицы папок и файлов, затем загружает структуру хранилища.
-- ═══════════════════════════════════════════════════════════════════════════

-- ── Очистка таблиц ────────────────────────────────────────────────────────────

TRUNCATE FileServerAuditLog;
TRUNCATE AdminAuditLog;
TRUNCATE FileServerFiles;
TRUNCATE FileServerFolders RESTART IDENTITY CASCADE;

-- ── Корневая папка хранилища ──────────────────────────────────────────────────

INSERT INTO FileServerFolders (name, parent_id, fs_path, allowed_employee_ids, is_shared)
VALUES ('storage', NULL, 'storage', '[]', TRUE);

-- ── Подпапки корневой папки ───────────────────────────────────────────────────

INSERT INTO FileServerFolders (name, parent_id, fs_path, allowed_employee_ids, is_shared)
VALUES
    ('Общее',  1, 'storage/Общее', '[]', TRUE),
    ('Тест',   1, 'storage/Тест',  '[]', TRUE);

-- ── Тестовый файл в папке Тест ───────────────────────────────────────────────
-- uploaded_by ссылается на Employees(employee_id); используется id=1 (первый сотрудник)

INSERT INTO FileServerFiles (folder_id, name, fs_path, size_bytes, uploaded_by)
VALUES (3, 'test.txt', 'storage/Тест/test.txt', 78, 1);
