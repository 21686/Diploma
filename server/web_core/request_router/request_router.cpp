#include "request_router.hpp"

namespace webCore {

RequestRouter::RequestRouter()
    : authService_(std::make_unique<AuthService>()) {}

std::unique_ptr<RequestRouter> RequestRouter::Create() {
  return std::unique_ptr<RequestRouter>(new RequestRouter());
}

error RequestRouter::HandleRequest(const crow::request& req,
                                   crow::response& res,
                                   const std::string& /*path*/) {
  static auto logger = kvalog::CreateLogger("web", "RequestRouter");

  try {
    auto jsonBody = nlohmann::json::parse(req.body);

    if (!jsonBody.contains("requestType")) {
      res.code = 400;
      res.add_header("Content-Type", "application/json");
      res.write(R"({"error": "Missing 'requestType' field"})");
      logger.Warning("Missing 'requestType' in request");
      return nullptr;
    }

    std::string requestType = jsonBody["requestType"].get<std::string>();
    logger.Debug(std::format("Received request type: {}", requestType));

    if (requestType == "authRequest") {
      auto [token, err] = authService_->Authenticate(jsonBody);
      if (err) {
        res.code = 401;
        res.add_header("Content-Type", "application/json");
        res.write(R"({"error": ")" + err->What() + "\"}");
        logger.Error(std::format("Auth failed: {}", err->What()));
      } else {
        res.code = 200;
        res.add_header("Content-Type", "application/json");
        res.write(R"({"token": ")" + token + "\"}");
        logger.Info("Auth successful");
      }
    } else {
      res.code = 400;
      res.add_header("Content-Type", "application/json");
      res.write(R"({"error": "Unknown requestType: )" + requestType + "\"}");
      logger.Warning(std::format("Unknown requestType: {}", requestType));
    }

  } catch (const nlohmann::json::exception& e) {
    res.code = 400;
    res.add_header("Content-Type", "application/json");
    res.write(R"({"error": "Invalid JSON"})");
    logger.Error(std::format("JSON parse error: {}", e.what()));
  } catch (const std::exception& e) {
    res.code = 500;
    res.add_header("Content-Type", "application/json");
    res.write(R"({"error": "Internal server error"})");
    logger.Critical(std::format("Unexpected exception: {}", e.what()));
  }

  // ❌ НЕ вызываем res.end() — Crow сделает это автоматически
  return nullptr;
}

}  // namespace webCore