#pragma once

#include <errors/errors.hpp>
#include <string>
#include <tuple>

namespace webCore {

// Forward declarations
class PasswordHasher;

namespace passwordPolicy {
inline constexpr auto Algorithm = "pbkdf2_sha256";
inline constexpr auto Iterations = 100000;
inline constexpr auto SaltBytes = 16;
inline constexpr auto HashBytes = 32;
}  // namespace passwordPolicy

///
/// @brief
/// Hashes and verifies passwords using PBKDF2-SHA256.
/// Encoded format: pbkdf2_sha256$<iterations>$<salt_hex>$<hash_hex>
/// Recognises legacy plaintext entries to support gradual migration.
///
class PasswordHasher {
 public:
  /// [Hashing API]

  /// @brief Returns encoded hash for the given plaintext password
  /// @return [encoded, error]
  static std::tuple<std::string, error> Hash(const std::string& password);

  /// @brief Verifies a plaintext password against a stored value
  /// @return true if password matches (works for hashed and legacy plain values)
  static bool Verify(const std::string& password,
                     const std::string& storedValue);

  /// @brief Detects whether a stored value is already in PBKDF2 format
  static bool IsHashed(const std::string& storedValue);
};

}  // namespace webCore
