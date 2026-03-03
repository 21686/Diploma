#pragma once

#include <crow.h>

#include <errors/errors.hpp>
#include <kvalog/kvalog.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

#include "auth_service.hpp"
#include "mail_service.hpp"
#include "messenger_service.hpp"
#include "services/profile_service/profile_service.hpp"

namespace webCore {

// Forward declarations
class RequestRouter;

// Type aliases
using RequestRouterPtr = std::shared_ptr<RequestRouter>;

///
/// @brief
/// Dispatches incoming HTTP requests to the appropriate service.
/// Owns AuthService, ProfileService, MessengerService, and MailService
/// instances.
///
class RequestRouter {
 public:
  /// [Fabric Methods]

  /// @brief Creates RequestRouter, loading configs from the given directory
  static RequestRouterPtr Create(const std::string& configDir = ".");

  /// [Route Handlers — Auth]

  /// @brief POST /api/v1/auth/login
  error HandleAuthRequest(const crow::request& req, crow::response& res);

  /// [Route Handlers — Profile]

  /// @brief GET /api/v1/profile?user_id=N
  error HandleProfileRequest(const crow::request& req, crow::response& res);

  /// [Route Handlers — Messenger]

  /// @brief POST /api/v1/messenger/send
  error HandleMessengerSend(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/messenger/history
  error HandleMessengerHistory(const crow::request& req, crow::response& res);

  /// [Route Handlers — Mail]

  /// @brief POST /api/v1/mail/send
  error HandleMailSend(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/mail/list?user_id=N[&folder_id=N&limit=N&offset=N]
  error HandleMailList(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/mail/delete?mail_id=N
  error HandleMailDelete(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/mail/move  body: {mail_id, folder_id}
  error HandleMailMove(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/mail/read  body: {mail_id}
  error HandleMailMarkRead(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/mail/folders?user_id=N
  error HandleMailGetFolders(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/mail/folders/create  body: {user_id, name}
  error HandleMailCreateFolder(const crow::request& req, crow::response& res);

  /// @brief PUT /api/v1/mail/folders/rename  body: {folder_id, new_name}
  error HandleMailRenameFolder(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/mail/folders/delete?folder_id=N
  error HandleMailDeleteFolder(const crow::request& req, crow::response& res);

  /// [Construction & Destruction]

#pragma region RequestRouter::Construct

  /// @brief Copy constructor is deleted
  RequestRouter(const RequestRouter&) = delete;
  /// @brief Copy operator is deleted
  RequestRouter& operator=(const RequestRouter&) = delete;

  /// @brief Config struct
  struct Config {
    std::string dbConfigPath;
    std::string grpcConfigPath;
  };

  /// @brief Constructor — use Create()
  explicit RequestRouter(const Config& config);

  /// @brief Destructor
  ~RequestRouter() = default;

#pragma endregion

 private:
#pragma region RequestRouter::PrivateMethods

  /// [JSON Helpers]

  /// @brief Parses request body as JSON
  error parseJsonBody(const std::string& body, nlohmann::json& outJson);

  /// @brief Validates the requestType field in JSON
  error validateRequestType(const nlohmann::json& json,
                            const std::string& expectedType);

  /// @brief Writes a JSON error response
  void writeError(crow::response& res, int code, const std::string& message);

  /// @brief Writes a JSON success response
  void writeJson(crow::response& res, int code, const nlohmann::json& body);

#pragma endregion

  /// [Properties]

  /// @brief Authentication service
  AuthServicePtr authService = nullptr;
  /// @brief Profile data service
  ProfileServicePtr profileService = nullptr;
  /// @brief Messenger HTTP→gRPC bridge
  messenger::MessengerServicePtr messengerService = nullptr;
  /// @brief Mail HTTP→gRPC bridge
  mailSvc::MailServicePtr mailService = nullptr;
};

}  // namespace webCore