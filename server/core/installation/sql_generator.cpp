#include "sql_generator.hpp"

#include <filesystem>
#include <sstream>
#include <unordered_map>

namespace sqlgen {

SqlGenerator::SqlGenerator(const std::string& configPath,
                           const std::string& outputPath)
    : configPath(configPath),
      outputPath(std::filesystem::path(outputPath)
                     .replace_extension(".sql")
                     .string()) {}

error SqlGenerator::Generate() {
  // Parse install_config.json
  Json::Value root;
  auto err = parseConfig(root);
  if (err) {
    return errors::Wrap(err, "Failed to parse config");
  }

  // Generate DDL schema
  const std::string schema = generateSchema();

  // Generate Employees + Departments INSERTs
  // employeeIds is populated here and reused for chats
  std::unordered_map<std::string, int> employeeIds;
  auto [employeesSql, employeesErr] =
      generateEmployeesAndDepartments(root, employeeIds);
  if (employeesErr) {
    return errors::Wrap(employeesErr,
                        "Failed to generate employees and departments");
  }

  // Generate Chats + ChatParticipants INSERTs
  auto [chatsSql, chatsErr] = generateChatsAndParticipants(root, employeeIds);
  if (chatsErr) {
    return errors::Wrap(chatsErr, "Failed to generate chats and participants");
  }

  // Combine all parts into a single SQL file
  const std::string fullSql =
      schema + "\n\n" + employeesSql + "\n\n" + chatsSql;

  err = writeSqlToFile(fullSql);
  if (err) {
    return errors::Wrap(err, "Failed to write SQL to file");
  }

  return nullptr;
}

// ── Private helpers
// ───────────────────────────────────────────────────────────

error SqlGenerator::parseConfig(Json::Value& root) const {
  std::ifstream configFile(this->configPath);
  if (!configFile.is_open()) {
    return errors::New("Unable to open config file: " + this->configPath);
  }

  Json::CharReaderBuilder builder;
  std::string parseErrors;
  const bool ok =
      Json::parseFromStream(builder, configFile, &root, &parseErrors);
  if (!ok) {
    return errors::New("JSON parse error: " + parseErrors);
  }

  return nullptr;
}

error SqlGenerator::writeSqlToFile(const std::string& sql) const {
  std::ofstream outFile(this->outputPath);
  if (!outFile.is_open()) {
    return errors::New("Unable to create output SQL file: " + this->outputPath);
  }
  outFile << sql;
  outFile.close();
  return nullptr;
}

std::string SqlGenerator::generateSchema() const {
  return R"sql(
-- PostgreSQL database schema for corporate system
-- Generated for ООО «ТехноСфера»
-- Requires PostgreSQL 12+

-- Create admin user (must be executed by a superuser, e.g., 'postgres')
DO $$
BEGIN
  IF NOT EXISTS (SELECT FROM pg_catalog.pg_roles WHERE rolname = 'admin') THEN
    CREATE USER admin WITH PASSWORD 'admin';
  END IF;
END
$$;

-- Note: CREATE DATABASE must be run separately (not in transaction).
-- Example: createdb -U postgres -E UTF8 -T template0 corporate_system

-- Connect to the target database before running the rest:
-- \c corporate_system

-- Table: Departments
CREATE TABLE IF NOT EXISTS Departments (
    department_id SERIAL PRIMARY KEY,
    name VARCHAR(255) NOT NULL,
    description TEXT NOT NULL,
    head_id INT,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX IF NOT EXISTS idx_departments_name ON Departments(name);

-- Table: Employees
CREATE TABLE IF NOT EXISTS Employees (
    employee_id SERIAL PRIMARY KEY,
    full_name VARCHAR(255) NOT NULL,
    email VARCHAR(255) NOT NULL UNIQUE,
    position VARCHAR(255) NOT NULL,
    password_hash TEXT NOT NULL,
    accessible_folders JSONB,
    avatar_path VARCHAR(1024),
    status VARCHAR(20) NOT NULL CHECK (status IN ('работает', 'уволен')),
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

-- Backfill columns for older installations that predate avatar_path/status.
ALTER TABLE Employees ADD COLUMN IF NOT EXISTS avatar_path VARCHAR(1024);
ALTER TABLE Employees ADD COLUMN IF NOT EXISTS status VARCHAR(20);
UPDATE Employees SET status = 'работает' WHERE status IS NULL OR status = '';

CREATE INDEX IF NOT EXISTS idx_employees_email ON Employees(email);
CREATE INDEX IF NOT EXISTS idx_employees_status ON Employees(status);
CREATE INDEX IF NOT EXISTS idx_employees_folders ON Employees USING GIN (accessible_folders);

-- Table: Sessions (client auth tokens)
CREATE TABLE IF NOT EXISTS sessions (
    session_id  SERIAL PRIMARY KEY,
    employee_id INT NOT NULL,
    token       VARCHAR(256) NOT NULL UNIQUE,
    expires_at  TIMESTAMP NOT NULL DEFAULT (CURRENT_TIMESTAMP + INTERVAL '24 hours'),
    FOREIGN KEY (employee_id) REFERENCES Employees(employee_id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_sessions_token      ON sessions(token);
CREATE INDEX IF NOT EXISTS idx_sessions_employee   ON sessions(employee_id);
CREATE INDEX IF NOT EXISTS idx_sessions_expires    ON sessions(expires_at);

-- Junction table: EmployeeDepartments (many-to-many)
CREATE TABLE IF NOT EXISTS EmployeeDepartments (
    employee_id INT NOT NULL,
    department_id INT NOT NULL,
    assigned_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (employee_id, department_id),
    FOREIGN KEY (employee_id) REFERENCES Employees(employee_id) ON DELETE CASCADE,
    FOREIGN KEY (department_id) REFERENCES Departments(department_id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_empdept_department ON EmployeeDepartments(department_id);

-- Table: Chats
CREATE TABLE IF NOT EXISTS Chats (
    chat_id SERIAL PRIMARY KEY,
    name VARCHAR(255),
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX IF NOT EXISTS idx_chats_name ON Chats(name);

-- Junction table: ChatParticipants
CREATE TABLE IF NOT EXISTS ChatParticipants (
    chat_id INT NOT NULL,
    employee_id INT NOT NULL,
    joined_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (chat_id, employee_id),
    FOREIGN KEY (chat_id) REFERENCES Chats(chat_id) ON DELETE CASCADE,
    FOREIGN KEY (employee_id) REFERENCES Employees(employee_id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_chatparticipants_employee ON ChatParticipants(employee_id);

-- Table: Messages
CREATE TABLE IF NOT EXISTS Messages (
    message_id BIGSERIAL PRIMARY KEY,
    chat_id INT NOT NULL,
    sender_id INT NOT NULL,
    sent_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    text_content TEXT,
    attached_file_path VARCHAR(1024),
    attached_file_name VARCHAR(1024),
    reply_to_message_id BIGINT DEFAULT NULL,
    FOREIGN KEY (chat_id) REFERENCES Chats(chat_id) ON DELETE CASCADE,
    FOREIGN KEY (sender_id) REFERENCES Employees(employee_id) ON DELETE RESTRICT,
    FOREIGN KEY (reply_to_message_id) REFERENCES Messages(message_id) ON DELETE SET NULL
);

-- Миграция: добавляем reply_to_message_id в уже существующие БД, где колонки нет.
-- CREATE TABLE IF NOT EXISTS не трогает существующую таблицу, поэтому нужна
-- отдельная инструкция ALTER.
ALTER TABLE Messages ADD COLUMN IF NOT EXISTS reply_to_message_id BIGINT DEFAULT NULL;

-- Миграция: добавляем attached_file_name (оригинальное имя файла для отображения).
-- Старые строки получают NULL — клиент в этом случае показывает basename из
-- attached_file_path как раньше.
ALTER TABLE Messages ADD COLUMN IF NOT EXISTS attached_file_name VARCHAR(1024);

DO $mig$
BEGIN
    IF NOT EXISTS (
        SELECT 1 FROM information_schema.table_constraints
        WHERE table_name = 'messages' AND constraint_name = 'messages_reply_to_message_id_fkey'
    ) THEN
        ALTER TABLE Messages
            ADD CONSTRAINT messages_reply_to_message_id_fkey
            FOREIGN KEY (reply_to_message_id)
            REFERENCES Messages(message_id) ON DELETE SET NULL;
    END IF;
END
$mig$;

CREATE INDEX IF NOT EXISTS idx_messages_chat_sent ON Messages(chat_id, sent_at);
CREATE INDEX IF NOT EXISTS idx_messages_sender ON Messages(sender_id);

-- Table: Mail
CREATE TABLE IF NOT EXISTS Mail (
    mail_id BIGSERIAL PRIMARY KEY,
    subject VARCHAR(500),
    body TEXT,
    attached_files JSONB,
    sender_id INT NOT NULL,
    receiver_id INT NOT NULL,
    cc_employee_ids JSONB,
    sent_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (sender_id) REFERENCES Employees(employee_id) ON DELETE RESTRICT,
    FOREIGN KEY (receiver_id) REFERENCES Employees(employee_id) ON DELETE RESTRICT
);

CREATE INDEX IF NOT EXISTS idx_mail_sender_sent ON Mail(sender_id, sent_at);
CREATE INDEX IF NOT EXISTS idx_mail_receiver ON Mail(receiver_id);

-- ─────────────────────────────────────────────────────────────────────────────
-- File Manager
-- ─────────────────────────────────────────────────────────────────────────────

-- Table: Admins (file-server administrators)
CREATE TABLE IF NOT EXISTS Admins (
    admin_id   SERIAL PRIMARY KEY,
    full_name  VARCHAR(255) NOT NULL,
    email      VARCHAR(255) NOT NULL UNIQUE,
    password_hash TEXT NOT NULL,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

-- Table: AdminSessions
CREATE TABLE IF NOT EXISTS AdminSessions (
    session_id  BIGSERIAL PRIMARY KEY,
    admin_id    INT NOT NULL REFERENCES Admins(admin_id) ON DELETE CASCADE,
    token       TEXT NOT NULL UNIQUE,
    created_at  BIGINT NOT NULL,
    expires_at  BIGINT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_adminsessions_token ON AdminSessions(token);
CREATE INDEX IF NOT EXISTS idx_adminsessions_admin ON AdminSessions(admin_id);

-- Table: FileServerFolders
CREATE TABLE IF NOT EXISTS FileServerFolders (
    folder_id            BIGSERIAL PRIMARY KEY,
    parent_id            BIGINT REFERENCES FileServerFolders(folder_id) ON DELETE CASCADE,
    name                 VARCHAR(255) NOT NULL,
    fs_path              VARCHAR(1024) NOT NULL,
    is_shared            BOOLEAN NOT NULL DEFAULT FALSE,
    allowed_employee_ids JSONB NOT NULL DEFAULT '[]',
    created_at           TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX IF NOT EXISTS idx_fsfolders_parent   ON FileServerFolders(parent_id);
CREATE INDEX IF NOT EXISTS idx_fsfolders_shared   ON FileServerFolders(is_shared);
CREATE INDEX IF NOT EXISTS idx_fsfolders_allowed  ON FileServerFolders USING GIN (allowed_employee_ids);

-- Table: FileServerFiles
CREATE TABLE IF NOT EXISTS FileServerFiles (
    file_id     BIGSERIAL PRIMARY KEY,
    folder_id   BIGINT NOT NULL REFERENCES FileServerFolders(folder_id) ON DELETE CASCADE,
    name        VARCHAR(255) NOT NULL,
    fs_path     VARCHAR(1024) NOT NULL,
    size_bytes  BIGINT NOT NULL DEFAULT 0,
    uploaded_by INT NOT NULL REFERENCES Employees(employee_id) ON DELETE RESTRICT,
    uploaded_at BIGINT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_fsfiles_folder ON FileServerFiles(folder_id);
CREATE INDEX IF NOT EXISTS idx_fsfiles_uploader ON FileServerFiles(uploaded_by);

-- Table: FileServerAuditLog
CREATE TABLE IF NOT EXISTS FileServerAuditLog (
    log_id      BIGSERIAL PRIMARY KEY,
    employee_id INT NOT NULL REFERENCES Employees(employee_id) ON DELETE RESTRICT,
    action      VARCHAR(64) NOT NULL,
    file_id     BIGINT,
    folder_id   BIGINT,
    file_name   VARCHAR(255),
    logged_at   BIGINT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_fsaudit_employee ON FileServerAuditLog(employee_id);
CREATE INDEX IF NOT EXISTS idx_fsaudit_logged   ON FileServerAuditLog(logged_at);

-- Table: AdminAuditLog
CREATE TABLE IF NOT EXISTS AdminAuditLog (
    log_id    BIGSERIAL PRIMARY KEY,
    admin_id  INT NOT NULL REFERENCES Admins(admin_id) ON DELETE RESTRICT,
    action    VARCHAR(64) NOT NULL,
    folder_id BIGINT,
    details   TEXT,
    logged_at BIGINT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_adminaudit_admin  ON AdminAuditLog(admin_id);
CREATE INDEX IF NOT EXISTS idx_adminaudit_logged ON AdminAuditLog(logged_at);

-- ─────────────────────────────────────────────────────────────────────────────
-- Task Board
-- ─────────────────────────────────────────────────────────────────────────────

-- Table: Boards
CREATE TABLE IF NOT EXISTS Boards (
    board_id   BIGSERIAL PRIMARY KEY,
    name       VARCHAR(255) NOT NULL,
    member_ids JSONB NOT NULL DEFAULT '[]',
    admin_ids  JSONB NOT NULL DEFAULT '[]',
    created_at BIGINT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_boards_members ON Boards USING GIN (member_ids);
CREATE INDEX IF NOT EXISTS idx_boards_admins  ON Boards USING GIN (admin_ids);

-- Table: BoardColumns
CREATE TABLE IF NOT EXISTS BoardColumns (
    column_id  BIGSERIAL PRIMARY KEY,
    board_id   BIGINT NOT NULL REFERENCES Boards(board_id) ON DELETE CASCADE,
    name       VARCHAR(255) NOT NULL,
    position   INT NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS idx_boardcolumns_board ON BoardColumns(board_id);

-- Table: BoardCards
CREATE TABLE IF NOT EXISTS BoardCards (
    card_id     BIGSERIAL PRIMARY KEY,
    column_id   BIGINT NOT NULL REFERENCES BoardColumns(column_id) ON DELETE CASCADE,
    board_id    BIGINT NOT NULL REFERENCES Boards(board_id) ON DELETE CASCADE,
    title       VARCHAR(500) NOT NULL,
    description TEXT,
    priority    VARCHAR(20) NOT NULL DEFAULT 'medium' CHECK (priority IN ('low', 'medium', 'high')),
    deadline    BIGINT,
    assignee_id INT REFERENCES Employees(employee_id) ON DELETE SET NULL,
    creator_id  INT NOT NULL REFERENCES Employees(employee_id) ON DELETE RESTRICT,
    position    INT NOT NULL DEFAULT 0,
    created_at  BIGINT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_boardcards_column   ON BoardCards(column_id);
CREATE INDEX IF NOT EXISTS idx_boardcards_board    ON BoardCards(board_id);
CREATE INDEX IF NOT EXISTS idx_boardcards_assignee ON BoardCards(assignee_id);

-- Table: BoardAuditLog
CREATE TABLE IF NOT EXISTS BoardAuditLog (
    log_id      BIGSERIAL PRIMARY KEY,
    board_id    BIGINT NOT NULL REFERENCES Boards(board_id) ON DELETE CASCADE,
    employee_id INT NOT NULL REFERENCES Employees(employee_id) ON DELETE RESTRICT,
    action      VARCHAR(64) NOT NULL,
    entity_type VARCHAR(32) NOT NULL,
    entity_id   BIGINT,
    details     TEXT,
    logged_at   BIGINT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_boardaudit_board    ON BoardAuditLog(board_id);
CREATE INDEX IF NOT EXISTS idx_boardaudit_employee ON BoardAuditLog(employee_id);
CREATE INDEX IF NOT EXISTS idx_boardaudit_logged   ON BoardAuditLog(logged_at);

-- Table: BoardCardChecklists (exactly one checklist per card)
CREATE TABLE IF NOT EXISTS BoardCardChecklists (
    checklist_id BIGSERIAL PRIMARY KEY,
    card_id      BIGINT NOT NULL UNIQUE REFERENCES BoardCards(card_id) ON DELETE CASCADE,
    board_id     BIGINT NOT NULL REFERENCES Boards(board_id) ON DELETE CASCADE,
    created_at   BIGINT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_boardchecklists_card  ON BoardCardChecklists(card_id);
CREATE INDEX IF NOT EXISTS idx_boardchecklists_board ON BoardCardChecklists(board_id);

-- Table: BoardCardChecklistItems (many per checklist)
CREATE TABLE IF NOT EXISTS BoardCardChecklistItems (
    item_id      BIGSERIAL PRIMARY KEY,
    checklist_id BIGINT NOT NULL REFERENCES BoardCardChecklists(checklist_id) ON DELETE CASCADE,
    text         VARCHAR(1000) NOT NULL,
    is_done      BOOLEAN NOT NULL DEFAULT FALSE,
    position     INT NOT NULL DEFAULT 0,
    created_at   BIGINT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_boardchecklistitems_list ON BoardCardChecklistItems(checklist_id);

-- Table: BoardCardComments (add and edit; delete is intentionally not exposed)
CREATE TABLE IF NOT EXISTS BoardCardComments (
    comment_id BIGSERIAL PRIMARY KEY,
    card_id    BIGINT NOT NULL REFERENCES BoardCards(card_id) ON DELETE CASCADE,
    board_id   BIGINT NOT NULL REFERENCES Boards(board_id) ON DELETE CASCADE,
    author_id  INT NOT NULL REFERENCES Employees(employee_id) ON DELETE RESTRICT,
    text       TEXT NOT NULL,
    created_at BIGINT NOT NULL,
    edited_at  BIGINT
);

CREATE INDEX IF NOT EXISTS idx_boardcomments_card  ON BoardCardComments(card_id);
CREATE INDEX IF NOT EXISTS idx_boardcomments_board ON BoardCardComments(board_id);

-- ─────────────────────────────────────────────────────────────────────────────
-- Event Calendar
-- ─────────────────────────────────────────────────────────────────────────────

-- Table: EventCalendar
CREATE TABLE IF NOT EXISTS EventCalendar (
    event_id      BIGSERIAL PRIMARY KEY,
    user_id       INT NOT NULL REFERENCES Employees(employee_id) ON DELETE CASCADE,
    title         VARCHAR(500) NOT NULL,
    event_date    BIGINT NOT NULL,
    event_time    VARCHAR(8) NOT NULL DEFAULT '00:00',
    department_id INT NOT NULL DEFAULT 0,
    is_read       BOOLEAN NOT NULL DEFAULT FALSE,
    created_at    BIGINT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_eventcalendar_user    ON EventCalendar(user_id);
CREATE INDEX IF NOT EXISTS idx_eventcalendar_date    ON EventCalendar(event_date);
CREATE INDEX IF NOT EXISTS idx_eventcalendar_dept    ON EventCalendar(department_id);

-- Table: Sessions (user auth sessions)
CREATE TABLE IF NOT EXISTS sessions (
    session_id  BIGSERIAL PRIMARY KEY,
    employee_id BIGINT NOT NULL REFERENCES Employees(employee_id) ON DELETE CASCADE,
    token       VARCHAR(256) NOT NULL UNIQUE,
    expires_at  BIGINT NOT NULL,
    created_at  BIGINT NOT NULL DEFAULT EXTRACT(EPOCH FROM NOW())::bigint
);

CREATE INDEX IF NOT EXISTS idx_sessions_token      ON sessions(token);
CREATE INDEX IF NOT EXISTS idx_sessions_employee   ON sessions(employee_id);
CREATE INDEX IF NOT EXISTS idx_sessions_expires    ON sessions(expires_at);

-- Grant privileges to 'admin' user on schema objects
GRANT ALL PRIVILEGES ON ALL TABLES IN SCHEMA public TO admin;
GRANT ALL PRIVILEGES ON ALL SEQUENCES IN SCHEMA public TO admin;
ALTER DEFAULT PRIVILEGES IN SCHEMA public GRANT ALL ON TABLES TO admin;
ALTER DEFAULT PRIVILEGES IN SCHEMA public GRANT ALL ON SEQUENCES TO admin;
)sql";
}

std::tuple<std::string, error> SqlGenerator::generateEmployeesAndDepartments(
    const Json::Value& root,
    std::unordered_map<std::string, int>& outEmployeeIds) const {
  const auto& employees = root["employees"];
  const auto& departments = root["departments"];

  if (!employees.isArray()) {
    return {"", errors::New("Config: 'employees' must be an array")};
  }
  if (!departments.isArray()) {
    return {"", errors::New("Config: 'departments' must be an array")};
  }

  std::ostringstream sql;
  sql << "-- Initial data: Employees and Departments\n";
  sql << "START TRANSACTION;\n\n";

  // Reset sequences to avoid conflicts on re-install
  sql << "-- Reset sequences\n";
  sql << "ALTER SEQUENCE IF EXISTS employees_employee_id_seq RESTART WITH 1;\n";
  sql << "ALTER SEQUENCE IF EXISTS departments_department_id_seq RESTART WITH "
         "1;\n\n";

  // Truncate in FK-safe order
  sql << "-- Clear existing data (FK-safe order)\n";
  sql << "TRUNCATE TABLE EmployeeDepartments, Employees, Departments RESTART "
         "IDENTITY CASCADE;\n\n";

  // Employees
  sql << "-- Employees\n";
  int empId = 1;
  for (const auto& emp : employees) {
    if (!emp.isObject()) {
      continue;
    }

    const auto fullName = emp.get("fullName", "").asString();
    const auto email = emp.get("email", "").asString();
    const auto position = emp.get("position", "").asString();
    const auto status = emp.get("status", "работает").asString();

    if (!emp.isMember("password_hash")) {
      return {"",
              errors::New("Missing 'password_hash' for employee: " + fullName)};
    }
    const auto passwordHash = emp["password_hash"].asString();

    Json::StreamWriterBuilder wbuilder;
    wbuilder["indentation"] = "";
    const auto foldersJson =
        emp.isMember("accessibleFolders")
            ? Json::writeString(wbuilder, emp["accessibleFolders"])
            : "[]";

    sql << "INSERT INTO Employees "
           "(employee_id, full_name, email, position, password_hash, "
           "accessible_folders, status) "
           "VALUES ("
        << empId << ", '" << escapeSqlString(fullName) << "', '"
        << escapeSqlString(email) << "', '" << escapeSqlString(position)
        << "', '" << escapeSqlString(passwordHash) << "', '"
        << escapeSqlString(foldersJson) << "', '" << escapeSqlString(status)
        << "');\n";

    outEmployeeIds[fullName] = empId;
    ++empId;
  }

  sql << "\n";

  // Departments + EmployeeDepartments
  sql << "-- Departments and members\n";
  int deptId = 1;
  for (const auto& dept : departments) {
    if (!dept.isObject()) {
      continue;
    }

    const auto name = dept.get("name", "").asString();
    const auto desc = dept.get("description", "").asString();

    // Determine head_id
    std::string headSql = "NULL";
    const auto headName = dept.get("head", "").asString();
    if (!headName.empty() && outEmployeeIds.count(headName)) {
      headSql = std::to_string(outEmployeeIds.at(headName));
    }

    sql << "INSERT INTO Departments (department_id, name, description, head_id) "
           "VALUES ("
        << deptId << ", '" << escapeSqlString(name) << "', '"
        << escapeSqlString(desc) << "', " << headSql << ");\n";

    // Insert all members (not just head)
    if (dept.isMember("members") && dept["members"].isArray()) {
      for (const auto& member : dept["members"]) {
        const auto memberName = member.asString();
        if (outEmployeeIds.count(memberName)) {
          sql << "INSERT INTO EmployeeDepartments (employee_id, department_id) "
                 "VALUES ("
              << outEmployeeIds.at(memberName) << ", " << deptId << ");\n";
        }
      }
    } else if (!headName.empty() && outEmployeeIds.count(headName)) {
      // Fallback: old config format with only head
      sql << "INSERT INTO EmployeeDepartments (employee_id, department_id) "
             "VALUES ("
          << outEmployeeIds.at(headName) << ", " << deptId << ");\n";
    }

    sql << "\n";
    ++deptId;
  }

  // Sync sequences after explicit IDs
  sql << "-- Sync sequences after explicit ID inserts\n";
  sql << "SELECT setval('employees_employee_id_seq', (SELECT MAX(employee_id) "
         "FROM Employees));\n";
  sql << "SELECT setval('departments_department_id_seq', (SELECT "
         "MAX(department_id) FROM Departments));\n\n";

  sql << "COMMIT;\n";
  return {sql.str(), nullptr};
}

std::tuple<std::string, error> SqlGenerator::generateChatsAndParticipants(
    const Json::Value& root,
    const std::unordered_map<std::string, int>& employeeIds) const {
  std::ostringstream sql;
  sql << "-- Initial data: Chats and ChatParticipants\n";
  sql << "START TRANSACTION;\n\n";

  // Reset and truncate in FK-safe order (Messages depend on Chats)
  sql << "-- Reset sequences\n";
  sql << "ALTER SEQUENCE IF EXISTS chats_chat_id_seq RESTART WITH 1;\n\n";

  sql << "-- Clear existing chat data (FK-safe order)\n";
  sql << "TRUNCATE TABLE Messages, ChatParticipants, Chats RESTART IDENTITY "
         "CASCADE;\n\n";

  sql << "-- General chat (always created, all employees are participants)\n";
  sql << "INSERT INTO Chats (chat_id, name) VALUES (1, 'Общий чат');\n";
  for (const auto& [name, employeeId] : employeeIds) {
    sql << "INSERT INTO ChatParticipants (chat_id, employee_id) VALUES (1, "
        << employeeId << ");\n";
  }
  sql << "\n";

  // Additional chats from config (optional)
  int chatId = 2;
  if (root.isMember("chats") && root["chats"].isArray()) {
    const auto& chats = root["chats"];
    sql << "-- Additional chats from install config\n";
    for (const auto& chat : chats) {
      if (!chat.isObject()) {
        continue;
      }

      const auto name = chat.get("name", "").asString();
      sql << "INSERT INTO Chats (chat_id, name) VALUES ("
          << chatId << ", '" << escapeSqlString(name) << "');\n";

      if (chat.isMember("participants") && chat["participants"].isArray()) {
        for (const auto& participant : chat["participants"]) {
          const auto participantName = participant.asString();
          if (employeeIds.count(participantName)) {
            sql << "INSERT INTO ChatParticipants (chat_id, employee_id) VALUES ("
                << chatId << ", " << employeeIds.at(participantName) << ");\n";
          }
        }
      }

      sql << "\n";
      ++chatId;
    }
  }

  // Sync sequence
  sql << "-- Sync sequence after explicit ID inserts\n";
  sql << "SELECT setval('chats_chat_id_seq', (SELECT MAX(chat_id) FROM "
         "Chats));\n\n";

  sql << "COMMIT;\n";
  return {sql.str(), nullptr};
}

std::string SqlGenerator::escapeSqlString(const std::string& input) {
  std::string result;
  result.reserve(input.size() * 2);
  for (const char c : input) {
    if (c == '\'') {
      result += "''";
    } else {
      result += c;
    }
  }
  return result;
}

}  // namespace sqlgen