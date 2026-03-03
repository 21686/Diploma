#pragma once

#include <string>

#include "errors/errors.hpp"

namespace externalMail {

///
/// @brief
/// Заглушка для отправки писем на внешние адреса (не сотрудники компании).
/// В будущем здесь будет реализация через SMTP (например, libcurl или
/// Boost.Asio).
///
class ExternalMailSender {
 public:
  /// @brief Отправляет письмо на внешний email-адрес
  /// @note В текущей реализации — заглушка. Логирует попытку и возвращает
  /// nullptr.
  static error Send(const std::string& toEmail, const std::string& fromName,
                    const std::string& subject, const std::string& body);
};

}  // namespace externalMail