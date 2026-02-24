#pragma once

#include <crow.h>

#include <errors/errors.hpp>
#include <kvalog/kvalog.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

#include "auth_service.hpp"
#include "kvalog/kvalog.hpp"
#include "messenger_service.hpp"

namespace webCore {

// Forward declarations
class RequestRouter;

// Type aliases
using RequestRouterPtr = std::shared_ptr<RequestRouter>;

///
/// @brief
/// RequestRouter dispatches incoming HTTP requests to the appropriate service.
/// Owns AuthService and MessengerService instances.
///
class RequestRouter {
 public:
  /// [Fabric Methods]

  /// @brief Creates RequestRouter with all services initialized
  static RequestRouterPtr Create();

  /// [Route Handlers]

  /// @brief POST /api/v1/auth/login
  error HandleAuthRequest(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/profile
  error HandleProfileRequest(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/messenger/send
  ///        Body: { requestType, sender_id, chat_id, text_content?,
  ///        attached_file_path? }
  error HandleMessengerSend(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/messenger/history
  ///        Params: chat_id, limit?, offset?, after_message_id?
  error HandleMessengerHistory(const crow::request& req, crow::response& res);

  /// [Construction & Destruction]

#pragma region RequestRouter::Construct

  /// @brief Copy constructor is deleted
  RequestRouter(const RequestRouter&) = delete;
  /// @brief Copy operator is deleted
  RequestRouter& operator=(const RequestRouter&) = delete;

  /// @brief Constructor — use Create()
  RequestRouter();

  /// @brief Destructor
  ~RequestRouter() = default;

#pragma endregion

 private:
#pragma region RequestRouter::PrivateMethods

  /// [JSON Helpers]

  /// @brief Parses request body as JSON
  error parseJsonBody(const std::string& body, nlohmann::json& outJson);

  /// @brief Checks requestType field in JSON
  error validateRequestType(const nlohmann::json& json,
                            const std::string& expectedType);

  /// @brief Writes JSON error response and ends it
  void writeError(crow::response& res, int code, const std::string& message);

  /// @brief Writes JSON success response and ends it
  void writeJson(crow::response& res, int code, const nlohmann::json& body);

#pragma endregion

  /// [Properties]

  /// @brief Authentication service
  std::unique_ptr<AuthService> authService = nullptr;
  /// @brief Messenger HTTP→gRPC bridge
  messenger::MessengerServicePtr messengerService = nullptr;
};

}  // namespace webCore