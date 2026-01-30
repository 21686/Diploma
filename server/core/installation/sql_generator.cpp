#include "sql_generator.hpp"

#include <unordered_map>

namespace sqlgen {

SqlGenerator::SqlGenerator(const std::string& configPath,
                           const std::string& outputPath)
    : configPath_(configPath), outputPath_(outputPath) {}

error SqlGenerator::Generate() {
  Json::Value root;
  auto err = parseConfig(root);
  if (err) {
    return errors::Wrap(err, "failed to parse config");
  }

  const std::string schema = generateSchema();
  const std::string data = generateInitialData(root);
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
-- MySQL database schema for corporate system
-- Requires MySQL 8.0+ for full JSON and CHECK constraints support

SET NAMES utf8mb4;
SET TIME_ZONE = '+00:00';

CREATE DATABASE IF NOT EXISTS corporate_system
  DEFAULT CHARACTER SET utf8mb4
  DEFAULT COLLATE utf8mb4_unicode_ci;

USE corporate_system;

-- Таблица отделов
CREATE TABLE IF NOT EXISTS Departments (
    department_id INT AUTO_INCREMENT PRIMARY KEY,
    name VARCHAR(255) NOT NULL,
    description TEXT NOT NULL,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    INDEX idx_name (name)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- Таблица сотрудников
CREATE TABLE IF NOT EXISTS Employees (
    employee_id INT AUTO_INCREMENT PRIMARY KEY,
    full_name VARCHAR(255) NOT NULL,
    email VARCHAR(255) NOT NULL UNIQUE,
    position VARCHAR(255) NOT NULL,
    accessible_folders JSON,  -- Native JSON type for validation and indexing
    status ENUM('работает', 'уволен') NOT NULL,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    INDEX idx_email (email),
    INDEX idx_status (status)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- Связь многие-ко-многим: сотрудник — отдел
CREATE TABLE IF NOT EXISTS EmployeeDepartments (
    employee_id INT NOT NULL,
    department_id INT NOT NULL,
    assigned_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (employee_id, department_id),
    FOREIGN KEY (employee_id) REFERENCES Employees(employee_id) ON DELETE CASCADE,
    FOREIGN KEY (department_id) REFERENCES Departments(department_id) ON DELETE CASCADE,
    INDEX idx_department (department_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- Таблица чатов
CREATE TABLE IF NOT EXISTS Chats (
    chat_id INT AUTO_INCREMENT PRIMARY KEY,
    name VARCHAR(255),
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    INDEX idx_name (name)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- Связь многие-ко-многим: участник — чат
CREATE TABLE IF NOT EXISTS ChatParticipants (
    chat_id INT NOT NULL,
    employee_id INT NOT NULL,
    joined_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (chat_id, employee_id),
    FOREIGN KEY (chat_id) REFERENCES Chats(chat_id) ON DELETE CASCADE,
    FOREIGN KEY (employee_id) REFERENCES Employees(employee_id) ON DELETE CASCADE,
    INDEX idx_employee (employee_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- Таблица сообщений
CREATE TABLE IF NOT EXISTS Messages (
    message_id BIGINT AUTO_INCREMENT PRIMARY KEY,
    chat_id INT NOT NULL,
    sender_id INT NOT NULL,
    sent_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    text_content TEXT,
    attached_file_path VARCHAR(1024),
    FOREIGN KEY (chat_id) REFERENCES Chats(chat_id) ON DELETE CASCADE,
    FOREIGN KEY (sender_id) REFERENCES Employees(employee_id) ON DELETE RESTRICT,
    INDEX idx_chat_sent (chat_id, sent_at),
    INDEX idx_sender (sender_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- Таблица почты
CREATE TABLE IF NOT EXISTS Mail (
    mail_id BIGINT AUTO_INCREMENT PRIMARY KEY,
    subject VARCHAR(500),
    body TEXT,
    attached_files JSON,  -- Native JSON for file lists
    sender_id INT NOT NULL,
    receiver_id INT NOT NULL,
    cc_employee_ids JSON,  -- Native JSON array of IDs
    sent_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (sender_id) REFERENCES Employees(employee_id) ON DELETE RESTRICT,
    FOREIGN KEY (receiver_id) REFERENCES Employees(employee_id) ON DELETE RESTRICT,
    INDEX idx_sender_sent (sender_id, sent_at),
    INDEX idx_receiver (receiver_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
)sql";
}

std::string SqlGenerator::generateInitialData(const Json::Value& root) const {
  std::ostringstream sql;
  sql << "\n-- Initial data from config\n";
  sql << "START TRANSACTION;\n\n";

  const auto& departments = root["departments"];
  const auto& employees = root["employees"];

  std::unordered_map<std::string, int> employeeNameToId;
  int empId = 1;

  // Вставка сотрудников
  for (const auto& emp : employees) {
    const std::string fullName = emp["fullName"].asString();
    const std::string email = emp["email"].asString();
    const std::string position = emp["position"].asString();
    const std::string status = emp["status"].asString();

    // Сериализуем папки как валидный JSON (без лишних пробелов)
    Json::StreamWriterBuilder wbuilder;
    wbuilder["indentation"] = "";
    const std::string foldersJson =
        Json::writeString(wbuilder, emp["accessibleFolders"]);

    sql << "INSERT INTO Employees (employee_id, full_name, email, position, "
           "accessible_folders, status) "
        << "VALUES (" << empId << ", '" << escapeSqlString(fullName) << "', '"
        << escapeSqlString(email) << "', '" << escapeSqlString(position)
        << "', "
        << "'" << escapeSqlString(foldersJson) << "', '"
        << escapeSqlString(status) << "');\n";

    employeeNameToId[fullName] = empId;
    ++empId;
  }

  sql << "\n";

  int deptId = 1;
  // Вставка отделов и связей
  for (const auto& dept : departments) {
    const std::string name = dept["name"].asString();
    const std::string desc = dept["description"].asString();
    const std::string head = dept["head"].asString();

    sql << "INSERT INTO Departments (department_id, name, description) "
        << "VALUES (" << deptId << ", '" << escapeSqlString(name) << "', '"
        << escapeSqlString(desc) << "');\n";

    // Назначаем руководителя отдела
    if (employeeNameToId.count(head)) {
      sql << "INSERT INTO EmployeeDepartments (employee_id, department_id) "
          << "VALUES (" << employeeNameToId[head] << ", " << deptId << ");\n";
    }

    ++deptId;
  }

  sql << "\nCOMMIT;\n";
  return sql.str();
}

// Экранирование для MySQL: одинарные кавычки и обратные слеши
std::string SqlGenerator::escapeSqlString(const std::string& input) {
  std::string result;
  result.reserve(input.size() * 2);
  for (const char c : input) {
    if (c == '\'') {
      result +=
          "\\'";  // В MySQL допустимо \' внутри строк в одинарных кавычках
    } else if (c == '\\') {
      result += "\\\\";
    } else {
      result += c;
    }
  }
  return result;
}

}  // namespace sqlgen