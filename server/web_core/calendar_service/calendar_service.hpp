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

///
/// @brief
/// Client wrapper over the CalendarService gRPC service.
///
class CalendarService {
 public:
  /// [Fabric Methods]

  /// @brief Connects to gRPC server at the given address
  static std::tuple<CalendarServicePtr, error> Create(
      const std::string& grpcAddress);

  /// [Calendar Operations]

  /// @brief Creates a new calendar event
  std::tuple<nlohmann::json, error> CreateEvent(int32_t userId,
                                                const std::string& title,
                                                int64_t eventDate,
                                                const std::string& eventTime,
                                                int32_t departmentId);

  /// @brief Returns events for the given user in a date range
  std::tuple<nlohmann::json, error> GetEvents(int32_t userId,
                                              int64_t dateFrom,
                                              int64_t dateTo);

  /// @brief Returns upcoming events within the given number of days
  std::tuple<nlohmann::json, error> GetUpcomingEvents(int32_t userId,
                                                      int32_t days);

  /// @brief Marks an event as read
  std::tuple<nlohmann::json, error> MarkEventRead(int64_t eventId,
                                                  int32_t userId);

  /// @brief Deletes an event
  error DeleteEvent(int64_t eventId, int32_t userId);

  /// @brief Checks if the user is a department head
  std::tuple<nlohmann::json, error> IsUserDepartmentHead(int32_t userId);

  /// [Construction & Destruction]

#pragma region CalendarService::Construct

  CalendarService(const CalendarService&) = delete;
  CalendarService& operator=(const CalendarService&) = delete;

  explicit CalendarService(std::shared_ptr<grpc::Channel> channel);

  ~CalendarService() = default;

#pragma endregion

 private:
  /// [Properties]

  /// @brief gRPC stub
  std::unique_ptr<calendar::CalendarService::Stub> stub = nullptr;
};

// ─────────────────────────────────────────────────────────────────────────────
// CalendarServiceImpl — gRPC server implementation
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Synchronous gRPC service implementation for the calendar service.
///
class CalendarServiceImpl final : public calendar::CalendarService::Service {
 public:
  /// [Construction & Destruction]

#pragma region CalendarServiceImpl::Construct

  explicit CalendarServiceImpl(const std::string& dbConnectionString);

  ~CalendarServiceImpl() override = default;

#pragma endregion

  /// @brief Verifies DB connection
  error Init();

  /// [Calendar RPCs]

  /// @brief Creates a calendar event
  grpc::Status CreateEvent(grpc::ServerContext* ctx,
                           const calendar::CreateEventRequest* req,
                           calendar::EventResponse* res) override;

  /// @brief Returns events for a user in a date range
  grpc::Status GetEvents(grpc::ServerContext* ctx,
                         const calendar::GetEventsRequest* req,
                         calendar::EventList* res) override;

  /// @brief Returns upcoming events within the given number of days
  grpc::Status GetUpcomingEvents(grpc::ServerContext* ctx,
                                 const calendar::GetUpcomingRequest* req,
                                 calendar::EventList* res) override;

  /// @brief Marks an event as read
  grpc::Status MarkEventRead(grpc::ServerContext* ctx,
                             const calendar::MarkReadRequest* req,
                             calendar::StatusResponse* res) override;

  /// @brief Deletes an event
  grpc::Status DeleteEvent(grpc::ServerContext* ctx,
                           const calendar::DeleteEventRequest* req,
                           calendar::StatusResponse* res) override;

  /// @brief Checks if the user is a department head
  grpc::Status IsUserDepartmentHead(
      grpc::ServerContext* ctx,
      const calendar::DepartmentHeadRequest* req,
      calendar::DepartmentHeadResponse* res) override;

 private:
#pragma region CalendarServiceImpl::PrivateMethods

  /// @brief Fills an EventInfo proto from a DB row
  void fillEvent(calendar::EventInfo* info, const pqxx::row& row);

#pragma endregion

  /// [Properties]

  /// @brief PostgreSQL connection
  std::unique_ptr<pqxx::connection> dbConnection = nullptr;
};

// ─────────────────────────────────────────────────────────────────────────────
// CalendarServer
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Builds and owns the gRPC server for the calendar service.
///
class CalendarServer {
 public:
  /// [Fabric Methods]

  /// @brief Builds and starts the gRPC server
  static std::tuple<CalendarServerPtr, error> Create(
      const std::string& address, const std::string& dbConnectionString);

  /// @brief Blocks until the server shuts down
  void Wait();

  /// @brief Gracefully stops the server
  void Shutdown();

  /// [Construction & Destruction]

#pragma region CalendarServer::Construct

  CalendarServer(const CalendarServer&) = delete;
  CalendarServer& operator=(const CalendarServer&) = delete;

  ~CalendarServer() = default;

#pragma endregion

 private:
  CalendarServer() = default;

  /// [Properties]

  /// @brief Service implementation
  std::unique_ptr<CalendarServiceImpl> serviceImpl = nullptr;

  /// @brief gRPC server
  std::unique_ptr<grpc::Server> server = nullptr;
};

// ── Free function
// ─────────────────────────────────────────────────────────────

/// @brief Starts the calendar server and blocks until shutdownFlag is set
error RunCalendarServer(const std::string& address,
                        const std::string& dbConnectionString,
                        const std::atomic<bool>& shutdownFlag);

}  // namespace calendarSvc
