#pragma once

#include <crow.h>

#include <errors/errors.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

#include "auth_service.hpp"
#include "kvalog/kvalog.hpp"

namespace webCore {

class RequestRouter {
 public:
  static std::unique_ptr<RequestRouter> Create();
  error HandleRequest(const crow::request& req, crow::response& res,
                      const std::string& path);

 private:
  RequestRouter();
  std::unique_ptr<AuthService> authService_;
};

}  // namespace webCore