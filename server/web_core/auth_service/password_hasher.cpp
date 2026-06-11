#include "password_hasher.hpp"

#include <openssl/evp.h>
#include <openssl/rand.h>

#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace webCore {

namespace {

std::string toHex(const std::vector<uint8_t>& bytes) {
  static const char* digits = "0123456789abcdef";
  std::string out;
  out.reserve(bytes.size() * 2);
  for (const auto byte : bytes) {
    out.push_back(digits[(byte >> 4) & 0x0F]);
    out.push_back(digits[byte & 0x0F]);
  }
  return out;
}

std::tuple<std::vector<uint8_t>, error> fromHex(const std::string& hex) {
  if (hex.size() % 2 != 0) {
    return {std::vector<uint8_t>{}, errors::New("Invalid hex string length")};
  }

  std::vector<uint8_t> out;
  out.reserve(hex.size() / 2);

  const auto digit = [](char c, int& value) -> bool {
    if (c >= '0' && c <= '9') {
      value = c - '0';
      return true;
    }
    if (c >= 'a' && c <= 'f') {
      value = c - 'a' + 10;
      return true;
    }
    if (c >= 'A' && c <= 'F') {
      value = c - 'A' + 10;
      return true;
    }
    return false;
  };

  for (std::size_t i = 0; i < hex.size(); i += 2) {
    int high = 0;
    int low = 0;
    if (!digit(hex[i], high) || !digit(hex[i + 1], low)) {
      return {std::vector<uint8_t>{}, errors::New("Invalid hex character")};
    }
    out.push_back(static_cast<uint8_t>((high << 4) | low));
  }
  return {out, nullptr};
}

bool constantTimeEqual(const std::vector<uint8_t>& a,
                       const std::vector<uint8_t>& b) {
  if (a.size() != b.size()) {
    return false;
  }
  uint8_t diff = 0;
  for (std::size_t i = 0; i < a.size(); ++i) {
    diff |= static_cast<uint8_t>(a[i] ^ b[i]);
  }
  return diff == 0;
}

std::tuple<std::vector<uint8_t>, error> pbkdf2(const std::string& password,
                                               const std::vector<uint8_t>& salt,
                                               int iterations,
                                               int outputLen) {
  std::vector<uint8_t> output(outputLen);
  const auto rc = PKCS5_PBKDF2_HMAC(
      password.data(), static_cast<int>(password.size()), salt.data(),
      static_cast<int>(salt.size()), iterations, EVP_sha256(), outputLen,
      output.data());
  if (rc != 1) {
    return {std::vector<uint8_t>{}, errors::New("PBKDF2 derivation failed")};
  }
  return {output, nullptr};
}

}  // namespace

std::tuple<std::string, error> PasswordHasher::Hash(
    const std::string& password) {
  if (password.empty()) {
    return {"", errors::New("Password must not be empty")};
  }

  std::vector<uint8_t> salt(passwordPolicy::SaltBytes);
  if (RAND_bytes(salt.data(), static_cast<int>(salt.size())) != 1) {
    return {"", errors::New("Failed to generate password salt")};
  }

  auto [hash, hashErr] =
      pbkdf2(password, salt, passwordPolicy::Iterations,
             passwordPolicy::HashBytes);
  if (hashErr) {
    return {"", errors::Wrap(hashErr, "Failed to hash password")};
  }

  std::ostringstream encoded;
  encoded << passwordPolicy::Algorithm << '$' << passwordPolicy::Iterations
          << '$' << toHex(salt) << '$' << toHex(hash);
  return {encoded.str(), nullptr};
}

bool PasswordHasher::IsHashed(const std::string& storedValue) {
  static const std::string prefix =
      std::string(passwordPolicy::Algorithm) + "$";
  return storedValue.compare(0, prefix.size(), prefix) == 0;
}

bool PasswordHasher::Verify(const std::string& password,
                            const std::string& storedValue) {
  if (storedValue.empty()) {
    return false;
  }

  // Legacy plaintext entries — migration period only
  if (!PasswordHasher::IsHashed(storedValue)) {
    return password == storedValue;
  }

  // Split encoded value into algorithm$iterations$salt$hash
  std::vector<std::string> parts;
  parts.reserve(4);
  std::size_t start = 0;
  for (std::size_t i = 0; i < storedValue.size(); ++i) {
    if (storedValue[i] == '$') {
      parts.push_back(storedValue.substr(start, i - start));
      start = i + 1;
    }
  }
  parts.push_back(storedValue.substr(start));
  if (parts.size() != 4) {
    return false;
  }

  int iterations = 0;
  try {
    iterations = std::stoi(parts[1]);
  } catch (...) {
    return false;
  }
  if (iterations <= 0) {
    return false;
  }

  auto [salt, saltErr] = fromHex(parts[2]);
  if (saltErr) {
    return false;
  }

  auto [expectedHash, hashErr] = fromHex(parts[3]);
  if (hashErr) {
    return false;
  }

  auto [actualHash, deriveErr] =
      pbkdf2(password, salt, iterations, static_cast<int>(expectedHash.size()));
  if (deriveErr) {
    return false;
  }

  return constantTimeEqual(actualHash, expectedHash);
}

}  // namespace webCore
