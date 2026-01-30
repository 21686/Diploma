#include "server_manager.hpp"

#include <database/db_client.hpp>  // предполагаемый интерфейс к БД

namespace server {

error resendAuthRequest(const std::string& localEmail,
                        const std::string& password) {
  auto checker = CheckAuthorisation::Create();
  return checker->VerifyCredentials(localEmail, password);
}

std::unique_ptr<CheckAuthorisation> CheckAuthorisation::Create() {
  return std::make_unique<CheckAuthorisation>();
}

error CheckAuthorisation::VerifyCredentials(const std::string& email,
                                            const std::string& password) {
  // Пример: вызов к БД (реализация зависит от вашего db_client)
  // Предположим, что dbClient->authenticate(email, password) возвращает error
  auto dbClient = db::Client::Create();  // фабрика
  return dbClient->Authenticate(email,
                                password);  // возвращает error при неудаче
}

}  // namespace server