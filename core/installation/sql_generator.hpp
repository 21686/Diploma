#pragma once
#ifndef SQL_GENERATOR_HPP
#define SQL_GENERATOR_HPP

#include <memory>
#include <string>

#include "errors.hpp"

namespace Json {
class Value;
}

namespace sqlgen {

/**
 * @brief Generates SQL schema and initial data based on company config.
 */
class SqlGenerator {
 public:
  /**
   * @brief Constructs generator with path to config and output file.
   */
  SqlGenerator(const std::string& configPath, const std::string& outputPath);

  /**
   * @brief Parses config and writes SQL to output file.
   * @return error if any step fails.
   */
  error Generate();

 private:
  std::string configPath_;
  std::string outputPath_;

  error parseConfig(Json::Value& root) const;
  error writeSqlToFile(const std::string& sql) const;
  std::string generateSchema() const;
  std::string generateInitialData(const Json::Value& root) const;
};

}  // namespace sqlgen

#endif  // SQL_GENERATOR_HPP