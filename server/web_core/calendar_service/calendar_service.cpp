#include "calendar_service.hpp"

namespace calendarSvc {

// ── Helpers
// ───────────────────────────────────────────────────────────────────

static int64_t nowUnix() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

// ─────────────────────────────────────────────────────────────────────────────
// CalendarService (gRPC client)
// ─────────────────────────────────────────────────────────────────────────────

CalendarService::CalendarService(std::shared_ptr<grpc::Channel> channel)
    : stub(calendar::CalendarService::NewStub(channel)) {}

std::tuple<CalendarServicePtr, error> CalendarService::Create(
    const std::string& grpcAddress) {
  if (grpcAddress.empty()) {
    return {nullptr, errors::New("gRPC address must not be empty")};
  }
  auto channel =
      grpc::CreateChannel(grpcAddress, grpc::InsecureChannelCredentials());
  return {std::make_shared<CalendarService>(std::move(channel)), nullptr};
}

std::tuple<nlohmann::json, error> CalendarService::CreateEvent(
    int32_t userId, const std::string& title, int64_t eventDate,
    const std::string& eventTime, int32_t departmentId) {
  grpc::ClientContext ctx;
  calendar::CreateEventRequest req;
  req.set_user_id(userId);
  req.set_title(title);
  req.set_event_date(eventDate);
  req.set_event_time(eventTime);
  req.set_department_id(departmentId);

  calendar::EventResponse res;
  const auto status = this->stub->CreateEvent(&ctx, req, &res);
  if (!status.ok()) {
    return std::make_tuple(nlohmann::json{},
                           errors::New(status.error_message()));
  }
  if (!res.error().empty()) {
    return std::make_tuple(nlohmann::json{}, errors::New(res.error()));
  }

  const auto& e = res.event();
  return {nlohmann::json{{"event_id", e.event_id()},
                         {"user_id", e.user_id()},
                         {"title", e.title()},
                         {"event_date", e.event_date()},
                         {"event_time", e.event_time()},
                         {"department_id", e.department_id()},
                         {"is_read", e.is_read()},
                         {"created_at", e.created_at()}},
          nullptr};
}

std::tuple<nlohmann::json, error> CalendarService::GetEvents(int32_t userId,
                                                             int64_t dateFrom,
                                                             int64_t dateTo) {
  grpc::ClientContext ctx;
  calendar::GetEventsRequest req;
  req.set_user_id(userId);
  req.set_date_from(dateFrom);
  req.set_date_to(dateTo);

  calendar::EventList res;
  const auto status = this->stub->GetEvents(&ctx, req, &res);
  if (!status.ok()) {
    return std::make_tuple(nlohmann::json{},
                           errors::New(status.error_message()));
  }
  if (!res.error().empty()) {
    return std::make_tuple(nlohmann::json{}, errors::New(res.error()));
  }

  nlohmann::json events = nlohmann::json::array();
  for (const auto& e : res.events()) {
    events.push_back({{"event_id", e.event_id()},
                      {"user_id", e.user_id()},
                      {"title", e.title()},
                      {"event_date", e.event_date()},
                      {"event_time", e.event_time()},
                      {"department_id", e.department_id()},
                      {"is_read", e.is_read()},
                      {"created_at", e.created_at()}});
  }
  return {events, nullptr};
}

std::tuple<nlohmann::json, error> CalendarService::GetUpcomingEvents(
    int32_t userId, int32_t days) {
  grpc::ClientContext ctx;
  calendar::GetUpcomingRequest req;
  req.set_user_id(userId);
  req.set_days(days);

  calendar::EventList res;
  const auto status = this->stub->GetUpcomingEvents(&ctx, req, &res);
  if (!status.ok()) {
    return std::make_tuple(nlohmann::json{},
                           errors::New(status.error_message()));
  }
  if (!res.error().empty()) {
    return std::make_tuple(nlohmann::json{}, errors::New(res.error()));
  }

  nlohmann::json events = nlohmann::json::array();
  for (const auto& e : res.events()) {
    events.push_back({{"event_id", e.event_id()},
                      {"user_id", e.user_id()},
                      {"title", e.title()},
                      {"event_date", e.event_date()},
                      {"event_time", e.event_time()},
                      {"department_id", e.department_id()},
                      {"is_read", e.is_read()},
                      {"created_at", e.created_at()}});
  }
  return {events, nullptr};
}

std::tuple<nlohmann::json, error> CalendarService::MarkEventRead(
    int64_t eventId, int32_t userId) {
  grpc::ClientContext ctx;
  calendar::MarkReadRequest req;
  req.set_event_id(eventId);
  req.set_user_id(userId);

  calendar::StatusResponse res;
  const auto status = this->stub->MarkEventRead(&ctx, req, &res);
  if (!status.ok()) {
    return std::make_tuple(nlohmann::json{},
                           errors::New(status.error_message()));
  }
  if (!res.ok()) {
    return std::make_tuple(nlohmann::json{}, errors::New(res.error()));
  }
  return std::make_tuple(nlohmann::json{{"ok", true}}, nullptr);
}

error CalendarService::DeleteEvent(int64_t eventId, int32_t userId) {
  grpc::ClientContext ctx;
  calendar::DeleteEventRequest req;
  req.set_event_id(eventId);
  req.set_user_id(userId);

  calendar::StatusResponse res;
  const auto status = this->stub->DeleteEvent(&ctx, req, &res);
  if (!status.ok()) {
    return errors::New(status.error_message());
  }
  if (!res.ok()) {
    return errors::New(res.error());
  }
  return nullptr;
}

std::tuple<nlohmann::json, error> CalendarService::IsUserDepartmentHead(
    int32_t userId) {
  grpc::ClientContext ctx;
  calendar::DepartmentHeadRequest req;
  req.set_user_id(userId);

  calendar::DepartmentHeadResponse res;
  const auto status = this->stub->IsUserDepartmentHead(&ctx, req, &res);
  if (!status.ok()) {
    return std::make_tuple(nlohmann::json{},
                           errors::New(status.error_message()));
  }
  if (!res.error().empty()) {
    return std::make_tuple(nlohmann::json{}, errors::New(res.error()));
  }
  return std::make_tuple(nlohmann::json{{"is_head", res.is_head()},
                                        {"department_id", res.department_id()}},
                         nullptr);
}

// ─────────────────────────────────────────────────────────────────────────────
// CalendarServiceImpl (gRPC server)
// ─────────────────────────────────────────────────────────────────────────────

CalendarServiceImpl::CalendarServiceImpl(
    const std::string& dbConnectionString) {
  try {
    dbConnection = std::make_unique<pqxx::connection>(dbConnectionString);
  } catch (const std::exception& e) {
    std::println("[WARN] CalendarService: DB connect failed: {}", e.what());
  }
}

error CalendarServiceImpl::Init() {
  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return errors::New("Failed to open database connection");
  }
  return nullptr;
}

void CalendarServiceImpl::fillEvent(calendar::EventInfo* info,
                                    const pqxx::row& row) {
  info->set_event_id(row["event_id"].as<int64_t>());
  info->set_user_id(row["user_id"].as<int32_t>());
  info->set_title(row["title"].as<std::string>());
  info->set_event_date(row["event_date"].as<int64_t>());
  info->set_event_time(row["event_time"].as<std::string>());
  info->set_department_id(row["department_id"].as<int32_t>());
  info->set_is_read(row["is_read"].as<bool>());
  info->set_created_at(row["created_at"].as<int64_t>());
}

grpc::Status CalendarServiceImpl::CreateEvent(
    grpc::ServerContext* /*ctx*/, const calendar::CreateEventRequest* req,
    calendar::EventResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);
    const auto rows = txn.exec_params(
        "INSERT INTO EventCalendar "
        "(user_id, title, event_date, event_time, department_id, is_read, "
        "created_at) "
        "VALUES ($1, $2, $3, $4, $5, FALSE, $6) "
        "RETURNING event_id, user_id, title, event_date, event_time, "
        "department_id, is_read, created_at",
        req->user_id(), req->title(), req->event_date(), req->event_time(),
        req->department_id(), nowUnix());
    txn.commit();

    if (rows.empty()) {
      res->set_error("Failed to create event");
      return grpc::Status::OK;
    }
    this->fillEvent(res->mutable_event(), rows[0]);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status CalendarServiceImpl::GetEvents(
    grpc::ServerContext* /*ctx*/, const calendar::GetEventsRequest* req,
    calendar::EventList* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    // Get user's departments
    const auto deptRows = txn.exec_params(
        "SELECT department_id FROM EmployeeDepartments WHERE employee_id = $1",
        req->user_id());

    std::vector<int32_t> deptIds;
    for (const auto& r : deptRows) {
      deptIds.push_back(r["department_id"].as<int32_t>());
    }

    // Query: own events OR department events user belongs to
    pqxx::result rows;
    if (deptIds.empty()) {
      rows = txn.exec_params(
          "SELECT event_id, user_id, title, event_date, event_time, "
          "department_id, is_read, created_at "
          "FROM EventCalendar "
          "WHERE event_date >= $1 AND event_date <= $2 "
          "AND (user_id = $3 OR department_id = 0 AND user_id = $3) "
          "ORDER BY event_date ASC, event_time ASC",
          req->date_from(), req->date_to(), req->user_id());
    } else {
      // Build department id list for IN clause
      std::string deptList = "(";
      for (size_t i = 0; i < deptIds.size(); ++i) {
        if (i > 0) deptList += ",";
        deptList += std::to_string(deptIds[i]);
      }
      deptList += ")";

      rows = txn.exec_params(
          "SELECT event_id, user_id, title, event_date, event_time, "
          "department_id, is_read, created_at "
          "FROM EventCalendar "
          "WHERE event_date >= $1 AND event_date <= $2 "
          "AND (user_id = $3 OR department_id = ANY($4::int[])) "
          "ORDER BY event_date ASC, event_time ASC",
          req->date_from(), req->date_to(), req->user_id(), "{" + [&]() {
            std::string s;
            for (size_t i = 0; i < deptIds.size(); ++i) {
              if (i > 0) s += ",";
              s += std::to_string(deptIds[i]);
            }
            return s;
          }() + "}");
    }
    txn.commit();

    for (const auto& row : rows) {
      this->fillEvent(res->add_events(), row);
    }
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status CalendarServiceImpl::GetUpcomingEvents(
    grpc::ServerContext* /*ctx*/, const calendar::GetUpcomingRequest* req,
    calendar::EventList* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    const int64_t now = nowUnix();
    const int64_t until = now + static_cast<int64_t>(req->days()) * 86400;

    // Get user's departments
    const auto deptRows = txn.exec_params(
        "SELECT department_id FROM EmployeeDepartments WHERE employee_id = $1",
        req->user_id());

    std::vector<int32_t> deptIds;
    for (const auto& r : deptRows) {
      deptIds.push_back(r["department_id"].as<int32_t>());
    }

    pqxx::result rows;
    if (deptIds.empty()) {
      rows = txn.exec_params(
          "SELECT event_id, user_id, title, event_date, event_time, "
          "department_id, is_read, created_at "
          "FROM EventCalendar "
          "WHERE event_date >= $1 AND event_date <= $2 "
          "AND user_id = $3 "
          "ORDER BY event_date ASC, event_time ASC",
          now, until, req->user_id());
    } else {
      std::string deptArr = "{";
      for (size_t i = 0; i < deptIds.size(); ++i) {
        if (i > 0) deptArr += ",";
        deptArr += std::to_string(deptIds[i]);
      }
      deptArr += "}";

      rows = txn.exec_params(
          "SELECT event_id, user_id, title, event_date, event_time, "
          "department_id, is_read, created_at "
          "FROM EventCalendar "
          "WHERE event_date >= $1 AND event_date <= $2 "
          "AND (user_id = $3 OR department_id = ANY($4::int[])) "
          "ORDER BY event_date ASC, event_time ASC",
          now, until, req->user_id(), deptArr);
    }
    txn.commit();

    for (const auto& row : rows) {
      this->fillEvent(res->add_events(), row);
    }
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status CalendarServiceImpl::MarkEventRead(
    grpc::ServerContext* /*ctx*/, const calendar::MarkReadRequest* req,
    calendar::StatusResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);
    txn.exec_params(
        "UPDATE EventCalendar SET is_read = TRUE "
        "WHERE event_id = $1 AND (user_id = $2 OR department_id IN "
        "(SELECT department_id FROM EmployeeDepartments WHERE employee_id = "
        "$2))",
        req->event_id(), req->user_id());
    txn.commit();
    res->set_ok(true);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
    res->set_ok(false);
  }
  return grpc::Status::OK;
}

grpc::Status CalendarServiceImpl::DeleteEvent(
    grpc::ServerContext* /*ctx*/, const calendar::DeleteEventRequest* req,
    calendar::StatusResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    // Only the creator can delete their own event
    const auto rows = txn.exec_params(
        "DELETE FROM EventCalendar WHERE event_id = $1 AND user_id = $2 "
        "RETURNING event_id",
        req->event_id(), req->user_id());
    txn.commit();

    if (rows.empty()) {
      res->set_error("Event not found or access denied");
      res->set_ok(false);
      return grpc::Status::OK;
    }
    res->set_ok(true);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
    res->set_ok(false);
  }
  return grpc::Status::OK;
}

grpc::Status CalendarServiceImpl::IsUserDepartmentHead(
    grpc::ServerContext* /*ctx*/, const calendar::DepartmentHeadRequest* req,
    calendar::DepartmentHeadResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);
    const auto rows = txn.exec_params(
        "SELECT department_id FROM Departments WHERE head_id = $1 LIMIT 1",
        req->user_id());
    txn.commit();

    if (rows.empty()) {
      res->set_is_head(false);
      res->set_department_id(0);
    } else {
      res->set_is_head(true);
      res->set_department_id(rows[0]["department_id"].as<int32_t>());
    }
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
    res->set_is_head(false);
    res->set_department_id(0);
  }
  return grpc::Status::OK;
}

// ─────────────────────────────────────────────────────────────────────────────
// CalendarServer
// ─────────────────────────────────────────────────────────────────────────────

std::tuple<CalendarServerPtr, error> CalendarServer::Create(
    const std::string& address, const std::string& dbConnectionString) {
  if (address.empty()) {
    return std::make_tuple(nullptr,
                           errors::New("gRPC address must not be empty"));
  }

  auto srv = std::shared_ptr<CalendarServer>(new CalendarServer());
  srv->serviceImpl = std::make_unique<CalendarServiceImpl>(dbConnectionString);

  const auto initErr = srv->serviceImpl->Init();
  if (initErr) {
    return std::make_tuple(
        nullptr, errors::Wrap(initErr, "CalendarServiceImpl::Init failed"));
  }

  grpc::ServerBuilder builder;
  builder.AddListeningPort(address, grpc::InsecureServerCredentials());
  builder.RegisterService(srv->serviceImpl.get());
  srv->server = builder.BuildAndStart();

  if (!srv->server) {
    return std::make_tuple(nullptr,
                           errors::New("Failed to build gRPC calendar server"));
  }

  return std::make_tuple(srv, nullptr);
}

void CalendarServer::Wait() {
  if (this->server) {
    this->server->Wait();
  }
}

void CalendarServer::Shutdown() {
  if (this->server) {
    this->server->Shutdown();
  }
}

error RunCalendarServer(const std::string& address,
                        const std::string& dbConnectionString,
                        const std::atomic<bool>& shutdownFlag) {
  auto [server, createErr] =
      CalendarServer::Create(address, dbConnectionString);
  if (createErr) {
    return errors::Wrap(createErr,
                        "RunCalendarServer: failed to create server");
  }

  std::println("[INFO] Calendar gRPC server listening on {}", address);

  while (!shutdownFlag.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }

  server->Shutdown();
  return nullptr;
}

}  // namespace calendarSvc
