#include "external_mail_stub.hpp"

#include <curl/curl.h>

#include <print>

#include "kvalog/kvalog.hpp"

namespace externalMail {

namespace policy {
inline constexpr auto SmtpServer = "smtp.gmail.com";
inline constexpr auto SmtpPort = 587;
inline constexpr auto SmtpUser = "your-email@gmail.com";
inline constexpr auto SmtpPass = "your-password";
inline constexpr auto FromEmail = "noreply@pulse-system.com";
}  // namespace policy

error ExternalMailSender::Send(const std::string& toEmail,
                               const std::string& fromName,
                               const std::string& subject,
                               const std::string& body) {
  kvalog::Logger::Context context;
  context.appName = "mail";
  context.moduleName = "ExternalMailSender";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  // Use configured SMTP settings
  const std::string smtpServer = policy::SmtpServer;
  const std::string smtpUser = policy::SmtpUser;
  const std::string smtpPass = policy::SmtpPass;
  const std::string fromEmail = policy::FromEmail;

  CURL* curl = curl_easy_init();
  if (!curl) {
    logger->Error("Failed to initialize libcurl");
    return errors::New("Failed to initialize libcurl");
  }

  // Set SMTP server
  curl_easy_setopt(
      curl, CURLOPT_URL,
      ("smtp://" + smtpServer + ":" + std::to_string(policy::SmtpPort))
          .c_str());
  curl_easy_setopt(curl, CURLOPT_USE_SSL, CURLUSESSL_ALL);

  // Authentication
  curl_easy_setopt(curl, CURLOPT_USERNAME, smtpUser.c_str());
  curl_easy_setopt(curl, CURLOPT_PASSWORD, smtpPass.c_str());

  // From
  curl_easy_setopt(curl, CURLOPT_MAIL_FROM, ("<" + fromEmail + ">").c_str());

  // To
  struct curl_slist* recipients = nullptr;
  recipients = curl_slist_append(recipients, toEmail.c_str());
  curl_easy_setopt(curl, CURLOPT_MAIL_RCPT, recipients);

  // Email content
  std::string emailContent = "From: " + fromName + " <" + fromEmail + ">\r\n";
  emailContent += "To: " + toEmail + "\r\n";
  emailContent += "Subject: " + subject + "\r\n";
  emailContent += "\r\n";
  emailContent += body + "\r\n";

  curl_easy_setopt(curl, CURLOPT_READFUNCTION, nullptr);
  curl_easy_setopt(curl, CURLOPT_READDATA, &emailContent);
  curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
  curl_easy_setopt(curl, CURLOPT_INFILESIZE, emailContent.size());

  // Perform
  CURLcode res = curl_easy_perform(curl);
  if (res != CURLE_OK) {
    logger->Error("SMTP send failed: " + std::string(curl_easy_strerror(res)));
    curl_slist_free_all(recipients);
    curl_easy_cleanup(curl);
    return errors::New("SMTP send failed: " +
                       std::string(curl_easy_strerror(res)));
  }

  curl_slist_free_all(recipients);
  curl_easy_cleanup(curl);

  logger->Info("External mail sent to " + toEmail + " subject: " + subject);
  std::println("[INFO] ExternalMailSender: sent to {}", toEmail);

  return nullptr;
}

}  // namespace externalMail