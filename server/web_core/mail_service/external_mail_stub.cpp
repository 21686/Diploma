#include "external_mail_stub.hpp"

#include <print>

#include "kvalog/kvalog.hpp"

namespace externalMail {

error ExternalMailSender::Send(const std::string& toEmail,
                               const std::string& fromName,
                               const std::string& subject,
                               const std::string& /*body*/) {
  static auto logger = kvalog::CreateLogger("mail", "ExternalMailSender");

  // TODO: Реализовать отправку через SMTP-клиент (например, libcurl или vmime)
  // Сейчас — заглушка: логируем намерение отправить письмо

  logger.Info("External mail stub: would send to='" + toEmail + "' from='" +
              fromName + "' subject='" + subject + "'");
  std::println("[STUB] ExternalMailSender: sending to {} (not implemented)",
               toEmail);

  return nullptr;
}

}  // namespace externalMail