-- ═══════════════════════════════════════════════════════════════════════════
-- Mail Service — Database Schema
-- Добавить в существующую схему базы данных
-- ═══════════════════════════════════════════════════════════════════════════

-- ── Папки почты ──────────────────────────────────────────────────────────────
-- Каждый пользователь имеет свои папки.
-- Системные папки (is_system = TRUE) создаются автоматически и не могут
-- быть удалены или переименованы пользователем.

CREATE TABLE IF NOT EXISTS MailFolders (
    folder_id   BIGSERIAL    PRIMARY KEY,
    user_id     INTEGER      NOT NULL,
    name        VARCHAR(100) NOT NULL,
    is_system   BOOLEAN      NOT NULL DEFAULT FALSE,
    created_at  TIMESTAMP WITH TIME ZONE DEFAULT NOW(),

    CONSTRAINT fk_mail_folder_user
        FOREIGN KEY (user_id)
        REFERENCES Employees(employee_id)
        ON DELETE CASCADE
);

-- Индекс для быстрого поиска папок по пользователю
CREATE INDEX IF NOT EXISTS idx_mail_folders_user
    ON MailFolders(user_id);

-- Уникальность имени папки в рамках одного пользователя
CREATE UNIQUE INDEX IF NOT EXISTS idx_mail_folders_user_name
    ON MailFolders(user_id, name);

-- ── Почтовые сообщения ───────────────────────────────────────────────────────
-- sender_id = 0   — письмо пришло с внешнего адреса (не сотрудник компании)
-- receiver_id = 0 — письмо отправлено на внешний адрес
-- folder_id NULL  — письмо не привязано к папке (например, исходящее
--                   на внешний адрес без внутреннего получателя)

CREATE TABLE IF NOT EXISTS Mails (
    mail_id         BIGSERIAL     PRIMARY KEY,
    sender_id       INTEGER       NOT NULL DEFAULT 0,
    sender_email    VARCHAR(255)  NOT NULL,
    sender_name     VARCHAR(255)  NOT NULL DEFAULT '',
    receiver_id     INTEGER       NOT NULL DEFAULT 0,
    receiver_email  VARCHAR(255)  NOT NULL,
    subject         VARCHAR(500)  NOT NULL DEFAULT '',
    body            TEXT          NOT NULL DEFAULT '',
    attached_file   VARCHAR(1024) NOT NULL DEFAULT '',
    folder_id       BIGINT        REFERENCES MailFolders(folder_id)
                                  ON DELETE SET NULL,
    sent_at         BIGINT        NOT NULL,
    is_read         BOOLEAN       NOT NULL DEFAULT FALSE
);

-- Индекс для быстрой фильтрации писем по получателю
CREATE INDEX IF NOT EXISTS idx_mails_receiver
    ON Mails(receiver_id);

-- Индекс для быстрой фильтрации писем по папке
CREATE INDEX IF NOT EXISTS idx_mails_folder
    ON Mails(folder_id);

-- Индекс для сортировки по времени отправки
CREATE INDEX IF NOT EXISTS idx_mails_sent_at
    ON Mails(sent_at DESC);

-- ── Системные папки по умолчанию ─────────────────────────────────────────────
-- Примечание: системные папки создаются сервером автоматически при первом
-- обращении пользователя (вызов GetFolders / GetMails).
-- Этот блок — только для справки о том, как выглядят записи.
--
-- INSERT INTO MailFolders (user_id, name, is_system)
-- VALUES (<user_id>, 'Все письма', TRUE),
--        (<user_id>, 'Спам',       TRUE);
