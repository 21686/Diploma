#include "sql_generator.hpp"

#include <unordered_map>  // Добавлен заголовок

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
-- Таблица отделов
CREATE TABLE IF NOT EXISTS Departments (
    department_id INTEGER PRIMARY KEY AUTOINCREMENT,
    name TEXT NOT NULL,
    description TEXT NOT NULL
);

-- Таблица сотрудников
CREATE TABLE IF NOT EXISTS Employees (
    employee_id INTEGER PRIMARY KEY AUTOINCREMENT,
    full_name TEXT NOT NULL,
    email TEXT NOT NULL UNIQUE,
    position TEXT NOT NULL,
    accessible_folders TEXT,  -- хранится как JSON-строка или CSV
    status TEXT CHECK(status IN ('работает', 'уволен')) NOT NULL
);

-- Связь многие-ко-многим: сотрудник — отдел
CREATE TABLE IF NOT EXISTS EmployeeDepartments (
    employee_id INTEGER NOT NULL,
    department_id INTEGER NOT NULL,
    PRIMARY KEY (employee_id, department_id),
    FOREIGN KEY (employee_id) REFERENCES Employees(employee_id) ON DELETE CASCADE,
    FOREIGN KEY (department_id) REFERENCES Departments(department_id) ON DELETE CASCADE
);

-- Таблица чатов
CREATE TABLE IF NOT EXISTS Chats (
    chat_id INTEGER PRIMARY KEY AUTOINCREMENT,
    name TEXT
);

-- Связь многие-ко-многим: участник — чат
CREATE TABLE IF NOT EXISTS ChatParticipants (
    chat_id INTEGER NOT NULL,
    employee_id INTEGER NOT NULL,
    PRIMARY KEY (chat_id, employee_id),
    FOREIGN KEY (chat_id) REFERENCES Chats(chat_id) ON DELETE CASCADE,
    FOREIGN KEY (employee_id) REFERENCES Employees(employee_id) ON DELETE CASCADE
);

-- Таблица сообщений
CREATE TABLE IF NOT EXISTS Messages (
    message_id INTEGER PRIMARY KEY AUTOINCREMENT,
    chat_id INTEGER NOT NULL,
    sender_id INTEGER NOT NULL,
    sent_at DATETIME DEFAULT CURRENT_TIMESTAMP,
    text_content TEXT,
    attached_file_path TEXT,  -- путь к файлу или NULL
    FOREIGN KEY (chat_id) REFERENCES Chats(chat_id) ON DELETE CASCADE,
    FOREIGN KEY (sender_id) REFERENCES Employees(employee_id) ON DELETE RESTRICT
);

-- Таблица почты
CREATE TABLE IF NOT EXISTS Mail (
    mail_id INTEGER PRIMARY KEY AUTOINCREMENT,
    subject TEXT,
    body TEXT,
    attached_files TEXT,  -- JSON-список путей
    sender_id INTEGER NOT NULL,
    receiver_id INTEGER NOT NULL,
    cc_employee_ids TEXT,  -- JSON-список ID в копии
    sent_at DATETIME DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (sender_id) REFERENCES Employees(employee_id) ON DELETE RESTRICT,
    FOREIGN KEY (receiver_id) REFERENCES Employees(employee_id) ON DELETE RESTRICT
);
)sql";
}

std::string SqlGenerator::generateInitialData(const Json::Value& root) const {
  std::ostringstream sql;
  sql << "\n-- Initial data from config\n";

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

    // Сериализуем папки как JSON-строку
    Json::StreamWriterBuilder wbuilder;
    wbuilder["indentation"] = "";
    const std::string foldersJson =
        Json::writeString(wbuilder, emp["accessibleFolders"]);

    sql << "INSERT INTO Employees (employee_id, full_name, email, position, "
           "accessible_folders, status) "
        << "VALUES (" << empId << ", '" << escapeSqlString(fullName) << "', '"
        << escapeSqlString(email) << "', '" << escapeSqlString(position)
        << "', '" << escapeSqlString(foldersJson) << "', '"
        << escapeSqlString(status) << "');\n";

    employeeNameToId[fullName] = empId;
    ++empId;
  }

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
             "VALUES ("
          << employeeNameToId[head] << ", " << deptId << ");\n";
    }

    ++deptId;
  }

  return sql.str();
}

// Простая экранировка одинарных кавычек для SQL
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