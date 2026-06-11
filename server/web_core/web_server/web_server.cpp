#include "web_server.hpp"

#include "kvalog/kvalog.hpp"
#include "request_router.hpp"

namespace webCore {

// ── Constructor / Destructor
// ─────────────────────────────────────────────────────

WebServer::WebServer(uint16_t port, const std::string& configDir)
    : port_(port),
      configDir_(configDir),
      app_(std::make_unique<crow::App<crow::CORSHandler>>()),
      router_(RequestRouter::Create(configDir)) {}

WebServer::~WebServer() { this->Stop(); }

std::unique_ptr<WebServer> WebServer::Create(uint16_t port,
                                             const std::string& configDir) {
  return std::unique_ptr<WebServer>(new WebServer(port, configDir));
}

// ── Routes
// ───────────────────────────────────────────────────────────────────────

void WebServer::setupRoutes() {
  // Configure CORS middleware
  auto& cors = this->app_->get_middleware<crow::CORSHandler>();
  cors.global()
      .origin("*")
      .methods("GET"_method, "POST"_method, "PUT"_method, "DELETE"_method,
               "OPTIONS"_method)
      .headers("Content-Type", "Accept", "Authorization");

  // ── Auth ────────────────────────────────────────────────────────────────

  CROW_ROUTE((*this->app_), "/api/v1/auth/login")
      .methods("POST"_method)([this](const crow::request& req) {
        static auto logger = kvalog::CreateLogger(
            kvalog::LogProfile::ColoredDefault,
            kvalog::Logger::Context{.appName = "web",
                                    .moduleName = "AuthHandler"});
        logger->Info("HandleAuthRequest invoked");
        crow::response res;
        this->router_->HandleAuthRequest(req, res);
        return res;
      });

  // ── Profile ─────────────────────────────────────────────────────────────

  CROW_ROUTE((*this->app_), "/api/v1/profile")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleProfileRequest(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/profile/change-password")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleProfileChangePassword(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/profile/avatar")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleProfileUploadAvatar(req, res);
        return res;
      });

  // ── Messenger ────────────────────────────────────────────────────────────

  CROW_ROUTE((*this->app_), "/api/v1/messenger/send")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMessengerSend(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/messenger/history")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMessengerHistory(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/messenger/edit")
      .methods("PUT"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMessengerEdit(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/messenger/chats")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMessengerListChats(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/messenger/chats/create")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMessengerCreateChat(req, res);
        return res;
      });

  // ── Mail ─────────────────────────────────────────────────────────────────

  CROW_ROUTE((*this->app_), "/api/v1/mail/send")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMailSend(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/mail/list")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMailList(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/mail/delete")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMailDelete(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/mail/move")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMailMove(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/mail/read")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMailMarkRead(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/mail/folders")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMailGetFolders(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/mail/folders/create")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMailCreateFolder(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/mail/folders/rename")
      .methods("PUT"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMailRenameFolder(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/mail/folders/delete")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMailDeleteFolder(req, res);
        return res;
      });

  // ── Admin Panel ───────────────────────────────────────────────────────────

  CROW_ROUTE((*this->app_), "/admin")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminServePanel(req, res);
        return res;
      });

  // ── File Manager — User ───────────────────────────────────────────────────

  CROW_ROUTE((*this->app_), "/api/v1/files/upload")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleFileUpload(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/files/download")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleFileDownload(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/files/rawdownload")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleRawFileDownload(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/files/folders")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleFileFolders(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/files/contents")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleFileContents(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/files/delete")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleFileDelete(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/attachments/upload")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAttachmentUpload(req, res);
        return res;
      });

  // ── File Manager — Admin ──────────────────────────────────────────────────

  CROW_ROUTE((*this->app_), "/api/v1/admin/login")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminLogin(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/validate")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminValidate(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/folders")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminGetFolders(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/folders/contents")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminFolderContents(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/folders/create")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminCreateFolder(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/folders/edit")
      .methods("PUT"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminEditFolder(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/folders/delete")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminDeleteFolder(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/employees")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminGetEmployees(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/employees/create")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminCreateEmployee(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/employees/update")
      .methods("PUT"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminUpdateEmployee(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/employees/delete")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminDeleteEmployee(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/departments")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminGetDepartments(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/departments/create")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminCreateDepartment(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/departments/members")
      .methods("PUT"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminSetDepartmentMembers(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/logs")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminGetLogs(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/logs/size")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminGetLogSize(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/logs/clear")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminClearLogs(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/server/action")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminServerAction(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/sessions")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminGetSessions(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/sessions/revoke")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminRevokeSession(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/ping")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandlePing(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/client-config")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleGetClientConfig(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/admin/client-config")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleAdminSaveClientConfig(req, res);
        return res;
      });

  // ── Board ────────────────────────────────────────────────────────────────

  CROW_ROUTE((*this->app_), "/api/v1/boards")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleBoardGetBoards(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/get")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleBoardGetBoard(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/create")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleBoardCreate(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/update")
      .methods("PUT"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleBoardUpdate(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/delete")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleBoardDelete(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/columns/create")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleColumnCreate(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/columns/update")
      .methods("PUT"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleColumnUpdate(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/columns/delete")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleColumnDelete(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/cards/create")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCardCreate(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/cards/update")
      .methods("PUT"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCardUpdate(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/cards/move")
      .methods("PUT"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCardMove(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/cards/delete")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCardDelete(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/employees")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleBoardGetEmployees(req, res);
        return res;
      });

  // ── Boards: card details (checklist + comments) ──────────────────────────

  CROW_ROUTE((*this->app_), "/api/v1/boards/cards/details")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCardGetDetails(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/cards/checklist/items")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCardAddChecklistItem(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/cards/checklist/items")
      .methods("PUT"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCardUpdateChecklistItem(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/cards/checklist/items")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCardDeleteChecklistItem(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/cards/comments")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCardAddComment(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/boards/cards/comments")
      .methods("PUT"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCardUpdateComment(req, res);
        return res;
      });

  // ── Calendar ─────────────────────────────────────────────────────────────

  CROW_ROUTE((*this->app_), "/api/v1/calendar/events/create")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCalendarCreateEvent(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/calendar/events")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCalendarGetEvents(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/calendar/upcoming")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCalendarUpcoming(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/calendar/events/read")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCalendarMarkRead(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/calendar/events/delete")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCalendarDeleteEvent(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/calendar/department-head")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleCalendarDeptHead(req, res);
        return res;
      });

  // ── TeleMost (WebRTC signaling)
  // ──────────────────────────────────────────────

  CROW_ROUTE((*this->app_), "/api/v1/telemost/rooms")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleTeleMostCreateRoom(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/telemost/rooms")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleTeleMostGetRoom(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/telemost/rooms")
      .methods("DELETE"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleTeleMostCloseRoom(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/telemost/rooms/join")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleTeleMostJoinRoom(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/telemost/signal")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleTeleMostSendSignal(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/telemost/signals")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleTeleMostGetSignals(req, res);
        return res;
      });

  CROW_ROUTE((*this->app_), "/api/v1/telemost/notify")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleTeleMostNotify(req, res);
        return res;
      });

  // ── Static assets (JS/CSS/fonts/images from public/assets/)
  // ─────────────────
  CROW_ROUTE((*this->app_), "/assets/<path>")
      .methods("GET"_method)(
          [this](const crow::request& /*req*/, const std::string& path) {
            crow::response res;
            this->router_->HandleStaticAsset("assets/" + path, res);
            return res;
          });

  // ── SPA catch-all — serve public/index.html for unknown GET routes
  // ──────────
  CROW_CATCHALL_ROUTE((*this->app_))
  ([this](const crow::request& req) {
    if (req.method == crow::HTTPMethod::Get) {
      crow::response res;
      this->router_->HandleSpaFallback(req, res);
      return res;
    }
    return crow::response(404);
  });
}

// ── Start / Stop
// ─────────────────────────────────────────────────────────────────

error WebServer::Start() {
  if (this->isRunning_) {
    return errors::New("Web server is already running");
  }

  this->setupRoutes();
  this->app_->port(this->port_).multithreaded();
  this->isRunning_ = true;

  this->serverThread_ = std::thread([this]() {
    try {
      this->app_->run();
    } catch (...) {
      this->isRunning_ = false;
    }
  });

  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "WebServer";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  logger->Info("Web server started on port {}", this->port_);
  return nullptr;
}

error WebServer::Stop() {
  if (!this->isRunning_) {
    return nullptr;
  }

  this->isRunning_ = false;
  this->app_->stop();

  if (this->serverThread_.joinable()) {
    this->serverThread_.join();
  }

  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "WebServer";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  logger->Info("Web server stopped");
  return nullptr;
}

}  // namespace webCore