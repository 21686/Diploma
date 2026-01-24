#include <iostream>
#include <string>

#include "installation/sql_generator.hpp"

/**
 * @brief Entry point for database schema generator.
 */
int main(int argc, char* argv[]) {
  if (argc != 3) {
    std::cerr << "Usage: " << argv[0] << " <config.json> <output.sql>\n";
    return 1;
  }

  const std::string configPath = argv[1];
  const std::string outputPath = argv[2];

  sqlgen::SqlGenerator generator(configPath, outputPath);
  auto err = generator.Generate();
  if (err) {
    std::cerr << "Error: " << err->What() << "\n";
    return 1;
  }

  std::println("[DONE] SQL schema successfully generated to: {}", outputPath);
  return 0;
}