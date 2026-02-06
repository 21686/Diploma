#include "sql_generator.hpp"

#include <filesystem>
#include <sstream>  // добавлено для std::ostringstream
#include <unordered_map>

namespace sqlgen {

SqlGenerator::SqlGenerator(const std::string& configPath,
                           const std::string& outputPath)
    : configPath_(configPath),
      outputPath_(std::filesystem::path(outputPath)
                      .replace_extension(".sql")
                      .string()) {}

error SqlGenerator::Generate() {
  Json::Value root;
  auto err = parseConfig(root);
  if (err) {
    return errors::Wrap(err, "failed to parse config");
  }

  const std::string schema = generateSchema();
  auto [data, dataErr] = generateInitialData(root);
  if (dataErr) {
    return errors::Wrap(dataErr, "failed to generate initial data");
  }

  const std::string fullSql = schema + "\n\n" + data;

  err = writeSqlToFile(fullSql);
  if (err) {
    return errors::Wrap(err, "failed to write SQL to file");
  }

  return nullptr;
}

error SqlGenerator::parseConfig(Json::Value& root) const {
  std::ifstream configFile(configPath_);
  if (!configFile.is_open()) {
    return errors::New("unable to open config file: " + configPath_);
  }

  Json::CharReaderBuilder builder;
  std::string parseErrors;
  const bool parsingSuccessful =
      Json::parseFromStream(builder, configFile, &root, &parseErrors);
  if (!parsingSuccessful) {
    return errors::New("JSON parse error: " + parseErrors);
  }

  return nullptr;
}

error SqlGenerator::writeSqlToFile(const std::string& sql) const {
  std::ofstream outFile(outputPath_);
  if (!outFile.is_open()) {
    return errors::New("unable to create output SQL file: " + outputPath_);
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
    status VARCHAR(20) NOT NULL CHECK (status IN ('работает', 'уволен')),
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX IF NOT EXISTS idx_employees_email ON Employees(email);
CREATE INDEX IF NOT EXISTS idx_employees_status ON Employees(status);
CREATE INDEX IF NOT EXISTS idx_employees_folders ON Employees USING GIN (accessible_folders);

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
    FOREIGN KEY (chat_id) REFERENCES Chats(chat_id) ON DELETE CASCADE,
    FOREIGN KEY (sender_id) REFERENCES Employees(employee_id) ON DELETE RESTRICT
);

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

-- Grant privileges to 'admin' user on schema objects
GRANT ALL PRIVILEGES ON ALL TABLES IN SCHEMA public TO admin;
GRANT ALL PRIVILEGES ON ALL SEQUENCES IN SCHEMA public TO admin;
ALTER DEFAULT PRIVILEGES IN SCHEMA public GRANT ALL ON TABLES TO admin;
ALTER DEFAULT PRIVILEGES IN SCHEMA public GRANT ALL ON SEQUENCES TO admin;
)sql";
}
std::tuple<std::string, error> SqlGenerator::generateInitialData(const Json::Value& root) const {
  std::ostringstream sql;
  sql << "\n-- Initial data from config\n";
  sql << "START TRANSACTION;\n\n";

  const auto& departments = root["departments"];
  const auto& employees = root["employees"];

  if (!employees.isArray() || !departments.isArray()) {
    return {"", errors::New(
        "invalid config structure: 'employees' or 'departments' is not an array"
    )};
  }

  std::unordered_map<std::string, int> employeeNameToId;
  int empId = 1;

  for (const auto& emp : employees) {
    if (!emp.isObject()) continue;

    const std::string fullName = emp.get("fullName", "").asString();
    const std::string email = emp.get("email", "").asString();
    const std::string position = emp.get("position", "").asString();
    const std::string status = emp.get("status", "").asString();

    if (!emp.isMember("password_hash")) {
      return {"", errors::New("missing 'password_hash' for employee: " + fullName)};
    }
    const std::string passwordHash = emp["password_hash"].asString();

    Json::StreamWriterBuilder wbuilder;
    wbuilder["indentation"] = "";
    const std::string foldersJson = emp.isMember("accessibleFolders")
        ? Json::writeString(wbuilder, emp["accessibleFolders"])
        : "[]";

    sql << "INSERT INTO Employees (employee_id, full_name, email, position, "
           "password_hash, accessible_folders, status) "
        << "VALUES (" << empId << ", '" << escapeSqlString(fullName) << "', '"
        << escapeSqlString(email) << "', '" << escapeSqlString(position)
        << "', '" << escapeSqlString(passwordHash) << "', '"
        << escapeSqlString(foldersJson) << "', '"
        << escapeSqlString(status) << "');\n";

    employeeNameToId[fullName] = empId;
    ++empId;
  }

  sql << "\n";

  int deptId = 1;
  for (const auto& dept : departments) {
    if (!dept.isObject()) continue;

    const std::string name = dept.get("name", "").asString();
    const std::string desc = dept.get("description", "").asString();
    const std::string head = dept.get("head", "").asString();

    sql << "INSERT INTO Departments (department_id, name, description) "
        << "VALUES (" << deptId << ", '" << escapeSqlString(name) << "', '"
        << escapeSqlString(desc) << "');\n";

    if (!head.empty() && employeeNameToId.count(head)) {
      sql << "INSERT INTO EmployeeDepartments (employee_id, department_id) "
          << "VALUES (" << employeeNameToId.at(head) << ", " << deptId << ");\n";
    }
    ++deptId;
  }

  sql << "\nCOMMIT;\n";
  return {sql.str(), nullptr};
}

// Escapes string for PostgreSQL: double single quotes
std::string SqlGenerator::escapeSqlString(const std::string& input) {
  std::string result;
  result.reserve(input.size() * 2);
  for (char c : input) {
    if (c == '\'') {
      result += "''";
    } else {
      result += c;
    }
  }
  return result;
}

}  // namespace sqlgen