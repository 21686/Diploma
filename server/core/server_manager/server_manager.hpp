#pragma once
#include <atomic>
#include <errors/errors.hpp>

namespace server {

extern std::atomic<bool> shutdownRequested;

/**
 * @brief Runs the gRPC server in blocking mode.
 * @return error::ErrorPtr on failure, nullptr on graceful shutdown.
 */

// Объявление функции из core
error resendAuthRequest(const std::string& localEmail,
                        const std::string& password);

// Класс для проверки авторизации через БД
class CheckAuthorisation {
 public:
  static std::unique_ptr<CheckAuthorisation> Create();

  error VerifyCredentials(const std::string& email,
                          const std::string& password);

 private:
  CheckAuthorisation() = default;
};

}  // namespace server