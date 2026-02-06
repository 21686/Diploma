#pragma once
#ifndef SQL_GENERATOR_HPP
#define SQL_GENERATOR_HPP

#include <json/json.h>
#include <format>
#include <errors/errors.hpp>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace Json {
class Value;
}

namespace sqlgen {

/**
 * @brief Generates PostgreSQL-compatible schema and initial data based on
 * company config.
 */
class SqlGenerator {
 public:
  /**
   * @brief Constructs generator with path to config and output file.
   */
  explicit SqlGenerator(const std::string& configPath,
                        const std::string& outputPath);

  /**
   * @brief Parses config and writes PostgreSQL SQL to output file.
   * @return error if any step fails.
   */
  error Generate();

 private:
  std::string configPath_;
  std::string outputPath_;

  error parseConfig(Json::Value& root) const;
  error writeSqlToFile(const std::string& sql) const;
  std::string generateSchema() const;
  std::tuple <std::string,error> generateInitialData(const Json::Value& root) const;
  static std::string escapeSqlString(const std::string& input);
};

}  // namespace sqlgen

#endif  // SQL_GENERATOR_HPP