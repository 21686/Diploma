#pragma once
#ifndef SQL_GENERATOR_HPP
#define SQL_GENERATOR_HPP

#include <json/json.h>

#include <errors/errors.hpp>
#include <format>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace Json {
class Value;
}  // namespace Json

namespace sqlgen {

///
/// @brief
/// Generates PostgreSQL-compatible schema and initial data
/// based on install_config.json.
///
/// Generates INSERT statements for:
///   - Employees
///   - Departments
///   - EmployeeDepartments (junction)
///   - Chats
///   - ChatParticipants (junction)
///
class SqlGenerator {
 public:
  /// @brief Constructs generator with path to install config and output file
  explicit SqlGenerator(const std::string& configPath,
                        const std::string& outputPath);

  /// @brief Parses config and writes PostgreSQL SQL to output file
  /// @return error if any step fails
  error Generate();

 private:
  /// @brief Path to install_config.json
  std::string configPath_;
  /// @brief Path to the output .sql file
  std::string outputPath_;

  /// @brief Parses JSON config into root value
  error parseConfig(Json::Value& root) const;

  /// @brief Writes the complete SQL string to outputPath_
  error writeSqlToFile(const std::string& sql) const;

  /// @brief Returns the full DDL schema (CREATE TABLE, indexes, grants)
  std::string generateSchema() const;

  /// @brief Generates INSERT statements for Employees and Departments
  std::tuple<std::string, error> generateEmployeesAndDepartments(
      const Json::Value& root,
      std::unordered_map<std::string, int>& outEmployeeIds) const;

  /// @brief Generates INSERT statements for Chats and ChatParticipants
  std::tuple<std::string, error> generateChatsAndParticipants(
      const Json::Value& root,
      const std::unordered_map<std::string, int>& employeeIds) const;

  /// @brief Escapes single quotes for PostgreSQL string literals
  static std::string escapeSqlString(const std::string& input);
};

}  // namespace sqlgen

#endif  // SQL_GENERATOR_HPP