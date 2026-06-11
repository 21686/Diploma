#pragma once

#include <crow.h>

#include <errors/errors.hpp>
#include <kvalog/kvalog.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

#include "auth_service.hpp"
#include "board_service.hpp"
#include "calendar_service.hpp"
#include "file_manager_service.hpp"
#include "mail_service.hpp"
#include "messenger_service.hpp"
#include "services/profile_service/profile_service.hpp"
#include "telemost_service.hpp"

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

  /// @brief POST /api/v1/profile/change-password  body: {user_id, current_password, new_password}
  error HandleProfileChangePassword(const crow::request& req, crow::response& res);

  /// [Route Handlers — Messenger]

  /// @brief POST /api/v1/messenger/send
  error HandleMessengerSend(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/messenger/history
  error HandleMessengerHistory(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/messenger/chats?user_id=N
  error HandleMessengerListChats(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/messenger/chats/create  body: {creator_id, name, member_ids[]}
  error HandleMessengerCreateChat(const crow::request& req, crow::response& res);

  /// @brief PUT /api/v1/messenger/edit  body: {message_id, user_id, text_content}
  /// Позволяет автору изменить текст своего сообщения в течение 30 минут
  /// с момента отправки.
  error HandleMessengerEdit(const crow::request& req, crow::response& res);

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

  /// [Route Handlers — File Manager — User]

  /// @brief POST /api/v1/files/upload  (multipart/form-data)
  error HandleFileUpload(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/files/download?file_id=N&user_id=N
  error HandleFileDownload(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/files/folders?user_id=N
  error HandleFileFolders(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/files/contents?folder_id=N&user_id=N
  error HandleFileContents(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/files/delete?file_id=N&user_id=N
  error HandleFileDelete(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/files/rawdownload?path=<relpath>&user_id=N
  error HandleRawFileDownload(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/attachments/upload  (multipart: user_id, file)
  /// Загружает файл вложения чата/почты без проверок прав доступа
  /// к файловому менеджеру. Возвращает относительный путь для сохранения
  /// в attached_file_path сообщения или attached_files письма.
  error HandleAttachmentUpload(const crow::request& req, crow::response& res);

  /// [Route Handlers — File Manager — Admin]

  /// @brief GET /admin
  error HandleAdminServePanel(const crow::request& req, crow::response& res);

  /// @brief GET /* — SPA catch-all, serves public/index.html
  error HandleSpaFallback(const crow::request& req, crow::response& res);

  /// @brief GET /assets/<file> — serves static assets with correct MIME type
  error HandleStaticAsset(const std::string& filePath, crow::response& res);

  /// @brief POST /api/v1/admin/login
  error HandleAdminLogin(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/admin/validate
  error HandleAdminValidate(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/admin/folders
  error HandleAdminGetFolders(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/admin/folders/contents?folder_id=N
  error HandleAdminFolderContents(const crow::request& req,
                                   crow::response& res);

  /// @brief POST /api/v1/admin/folders/create
  error HandleAdminCreateFolder(const crow::request& req, crow::response& res);

  /// @brief PUT /api/v1/admin/folders/edit
  error HandleAdminEditFolder(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/admin/folders/delete?folder_id=N
  error HandleAdminDeleteFolder(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/admin/employees
  error HandleAdminGetEmployees(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/admin/employees/create  body: {full_name, email, position, password, department_id}
  error HandleAdminCreateEmployee(const crow::request& req, crow::response& res);

  /// @brief PUT /api/v1/admin/employees/update  body: {employee_id, full_name, email, position, status, password}
  error HandleAdminUpdateEmployee(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/admin/employees/delete?employee_id=N
  error HandleAdminDeleteEmployee(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/admin/departments
  error HandleAdminGetDepartments(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/admin/departments/create  body: {name, description, member_ids[]}
  error HandleAdminCreateDepartment(const crow::request& req, crow::response& res);

  /// @brief PUT /api/v1/admin/departments/members  body: {department_id, member_ids[]}
  error HandleAdminSetDepartmentMembers(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/profile/avatar (multipart: user_id + avatar file)
  error HandleProfileUploadAvatar(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/admin/logs?lines=N
  error HandleAdminGetLogs(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/admin/logs/size
  error HandleAdminGetLogSize(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/admin/logs/clear
  error HandleAdminClearLogs(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/admin/server/action  body: {action: "start"|"stop"|"restart"}
  error HandleAdminServerAction(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/admin/sessions
  error HandleAdminGetSessions(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/admin/sessions/revoke?session_id=N
  error HandleAdminRevokeSession(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/ping (public, no auth — server availability check)
  error HandlePing(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/client-config (public)
  error HandleGetClientConfig(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/admin/client-config
  error HandleAdminSaveClientConfig(const crow::request& req, crow::response& res);

  /// [Route Handlers — Board]

  /// @brief GET /api/v1/boards?user_id=N
  error HandleBoardGetBoards(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/boards/get?board_id=N&user_id=N
  error HandleBoardGetBoard(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/boards/create  body: {name, member_ids, admin_ids, creator_id}
  error HandleBoardCreate(const crow::request& req, crow::response& res);

  /// @brief PUT /api/v1/boards/update  body: {board_id, name, member_ids, admin_ids, user_id}
  error HandleBoardUpdate(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/boards/delete?board_id=N&user_id=N
  error HandleBoardDelete(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/boards/columns/create  body: {board_id, name, user_id}
  error HandleColumnCreate(const crow::request& req, crow::response& res);

  /// @brief PUT /api/v1/boards/columns/update  body: {column_id, board_id, name, user_id}
  error HandleColumnUpdate(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/boards/columns/delete?column_id=N&board_id=N&user_id=N
  error HandleColumnDelete(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/boards/cards/create
  error HandleCardCreate(const crow::request& req, crow::response& res);

  /// @brief PUT /api/v1/boards/cards/update
  error HandleCardUpdate(const crow::request& req, crow::response& res);

  /// @brief PUT /api/v1/boards/cards/move  body: {card_id, board_id, new_column_id, new_position, user_id}
  error HandleCardMove(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/boards/cards/delete?card_id=N&board_id=N&user_id=N
  error HandleCardDelete(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/boards/employees
  error HandleBoardGetEmployees(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/boards/cards/details?card_id=N&board_id=N&user_id=N
  error HandleCardGetDetails(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/boards/cards/checklist/items  body: {card_id, board_id, text, user_id}
  error HandleCardAddChecklistItem(const crow::request& req,
                                   crow::response& res);

  /// @brief PUT /api/v1/boards/cards/checklist/items  body: {item_id, card_id, board_id, text, is_done, user_id}
  error HandleCardUpdateChecklistItem(const crow::request& req,
                                      crow::response& res);

  /// @brief DELETE /api/v1/boards/cards/checklist/items?item_id=N&card_id=N&board_id=N&user_id=N
  error HandleCardDeleteChecklistItem(const crow::request& req,
                                      crow::response& res);

  /// @brief POST /api/v1/boards/cards/comments  body: {card_id, board_id, text, user_id}
  error HandleCardAddComment(const crow::request& req, crow::response& res);

  /// @brief PUT /api/v1/boards/cards/comments  body: {comment_id, card_id, board_id, text, user_id}
  error HandleCardUpdateComment(const crow::request& req, crow::response& res);

  /// [Route Handlers — Calendar]

  /// @brief POST /api/v1/calendar/events/create
  error HandleCalendarCreateEvent(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/calendar/events?user_id=N&date_from=N&date_to=N
  error HandleCalendarGetEvents(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/calendar/upcoming?user_id=N&days=N
  error HandleCalendarUpcoming(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/calendar/events/read  body: {event_id, user_id}
  error HandleCalendarMarkRead(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/calendar/events/delete?event_id=N&user_id=N
  error HandleCalendarDeleteEvent(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/calendar/department-head?user_id=N
  error HandleCalendarDeptHead(const crow::request& req, crow::response& res);

  /// [Route Handlers — TeleMost (WebRTC signaling)]

  /// @brief POST /api/v1/telemost/rooms  body: {user_id}
  error HandleTeleMostCreateRoom(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/telemost/rooms/join  body: {room_id, user_id}
  error HandleTeleMostJoinRoom(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/telemost/rooms?room_id=X
  error HandleTeleMostGetRoom(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/telemost/signal  body: {room_id, from_user_id, to_user_id, type, payload}
  error HandleTeleMostSendSignal(const crow::request& req, crow::response& res);

  /// @brief GET /api/v1/telemost/signals?user_id=N
  error HandleTeleMostGetSignals(const crow::request& req, crow::response& res);

  /// @brief DELETE /api/v1/telemost/rooms?room_id=X&user_id=N
  error HandleTeleMostCloseRoom(const crow::request& req, crow::response& res);

  /// @brief POST /api/v1/telemost/notify  body: {callee_id, caller_name, room_id}
  error HandleTeleMostNotify(const crow::request& req, crow::response& res);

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
    std::string webConfigPath;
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

  /// [Auth Helpers]

  /// @brief Resolves the authenticated employee_id from the Authorization
  /// header. Replaces the legacy pattern of reading user_id from query/body.
  /// @return [employeeId, error] — error means 401 should be returned
  std::tuple<int32_t, error> requireAuth(const crow::request& req);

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
  /// @brief File manager HTTP→gRPC bridge
  fileMgr::FileManagerServicePtr fileManagerService = nullptr;
  /// @brief Absolute path to file storage root (read from web_config.json)
  std::string storageRoot_;
  /// @brief Board HTTP→gRPC bridge
  boardSvc::BoardServicePtr boardService = nullptr;
  /// @brief Calendar HTTP→gRPC bridge
  calendarSvc::CalendarServicePtr calendarService = nullptr;
  /// @brief TeleMost WebRTC signaling HTTP→gRPC bridge
  teleMostSvc::TeleMostServicePtr teleMostService = nullptr;
};

}  // namespace webCore