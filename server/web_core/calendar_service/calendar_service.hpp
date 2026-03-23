#pragma once

#include <grpcpp/grpcpp.h>
#include <grpcpp/server_builder.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <pqxx/pqxx>
#include <print>
#include <string>
#include <thread>
#include <vector>

#include "calendar/calendar.grpc.pb.h"
#include "calendar/calendar.pb.h"
#include "errors/errors.hpp"
#include "kvalog/kvalog.hpp"

namespace calendarSvc {

// Forward declarations
class CalendarService;
class CalendarServer;
class CalendarServiceImpl;

// Type aliases
using CalendarServicePtr = std::shared_ptr<CalendarService>;
using CalendarServerPtr  = std::shared_ptr<CalendarServer>;

// ─────────────────────────────────────────────────────────────────────────────
// CalendarService — gRPC client (used by RequestRouter)
// ─────────────────────────────────────────────────────────────────────────────

class CalendarService {
 public:
  static std::tuple<CalendarServicePtr, error> Create(
      const std::string& grpcAddress);

  std::tuple<nlohmann::json, error> CreateEvent(int32_t userId,
                                                const std::string& title,
                                                int64_t eventDate,
                                                const std::string& eventTime,
                                                int32_t departmentId);

  std::tuple<nlohmann::json, error> GetEvents(int32_t userId,
                                              int64_t dateFrom,
                                              int64_t dateTo);

  std::tuple<nlohmann::json, error> GetUpcomingEvents(int32_t userId,
                                                      int32_t days);

  std::tuple<nlohmann::json, error> MarkEventRead(int64_t eventId,
                                                  int32_t userId);

  error DeleteEvent(int64_t eventId, int32_t userId);

  std::tuple<nlohmann::json, error> IsUserDepartmentHead(int32_t userId);

#pragma region CalendarService::Construct
  CalendarService(const CalendarService&) = delete;
  CalendarService& operator=(const CalendarService&) = delete;
  explicit CalendarService(std::shared_ptr<grpc::Channel> channel);
  ~CalendarService() = default;
#pragma endregion

 private:
  std::unique_ptr<calendar::CalendarService::Stub> stub_;
};

// ─────────────────────────────────────────────────────────────────────────────
// CalendarServiceImpl — gRPC server implementation
// ─────────────────────────────────────────────────────────────────────────────

class CalendarServiceImpl final : public calendar::CalendarService::Service {
 public:
  explicit CalendarServiceImpl(const std::string& dbConnectionString);
  ~CalendarServiceImpl() override = default;

  error Init();

  grpc::Status CreateEvent(grpc::ServerContext* ctx,
                           const calendar::CreateEventRequest* req,
                           calendar::EventResponse* res) override;

  grpc::Status GetEvents(grpc::ServerContext* ctx,
                         const calendar::GetEventsRequest* req,
                         calendar::EventList* res) override;

  grpc::Status GetUpcomingEvents(grpc::ServerContext* ctx,
                                 const calendar::GetUpcomingRequest* req,
                                 calendar::EventList* res) override;

  grpc::Status MarkEventRead(grpc::ServerContext* ctx,
                             const calendar::MarkReadRequest* req,
                             calendar::StatusResponse* res) override;

  grpc::Status DeleteEvent(grpc::ServerContext* ctx,
                           const calendar::DeleteEventRequest* req,
                           calendar::StatusResponse* res) override;

  grpc::Status IsUserDepartmentHead(
      grpc::ServerContext* ctx,
      const calendar::DepartmentHeadRequest* req,
      calendar::DepartmentHeadResponse* res) override;

 private:
  void fillEvent(calendar::EventInfo* info, const pqxx::row& row);

  std::unique_ptr<pqxx::connection> dbConnection_;
};

// ─────────────────────────────────────────────────────────────────────────────
// CalendarServer
// ─────────────────────────────────────────────────────────────────────────────

class CalendarServer {
 public:
  static std::tuple<CalendarServerPtr, error> Create(
      const std::string& address, const std::string& dbConnectionString);

  void Wait();
  void Shutdown();

  CalendarServer(const CalendarServer&) = delete;
  CalendarServer& operator=(const CalendarServer&) = delete;
  ~CalendarServer() = default;

 private:
  CalendarServer() = default;
  std::unique_ptr<CalendarServiceImpl> serviceImpl_;
  std::unique_ptr<grpc::Server> server_;
};

// ── Free function
// ─────────────────────────────────────────────────────────────

error RunCalendarServer(const std::string& address,
                        const std::string& dbConnectionString,
                        const std::atomic<bool>& shutdownFlag);

}  // namespace calendarSvc
