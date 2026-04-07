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
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "board/board.grpc.pb.h"
#include "board/board.pb.h"
#include "errors/errors.hpp"
#include "kvalog/kvalog.hpp"

namespace boardSvc {

// Forward declarations
class BoardService;
class BoardServer;
class BoardServiceImpl;

// Type aliases
using BoardServicePtr = std::shared_ptr<BoardService>;
using BoardServerPtr = std::shared_ptr<BoardServer>;

// ─────────────────────────────────────────────────────────────────────────────
// BoardService — gRPC client (used by RequestRouter)
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Client wrapper over the BoardService gRPC service.
/// All methods return (result, error) pairs.
///
class BoardService {
 public:
  /// [Fabric Methods]

  /// @brief Connects to gRPC server at the given address
  static std::tuple<BoardServicePtr, error> Create(
      const std::string& grpcAddress);

  /// [Board Operations]

  /// @brief Returns all boards accessible to the given user
  std::tuple<nlohmann::json, error> GetBoards(int32_t userId);

  /// @brief Returns full board contents (columns + cards + members)
  std::tuple<nlohmann::json, error> GetBoard(int64_t boardId, int32_t userId);

  /// @brief Creates a new board; returns board info
  std::tuple<nlohmann::json, error> CreateBoard(
      const std::string& name, const std::vector<int32_t>& memberIds,
      const std::vector<int32_t>& adminIds, int32_t creatorId);

  /// @brief Updates board name and access lists (admin only)
  std::tuple<nlohmann::json, error> UpdateBoard(
      int64_t boardId, const std::string& name,
      const std::vector<int32_t>& memberIds,
      const std::vector<int32_t>& adminIds, int32_t userId);

  /// @brief Deletes a board (admin only)
  error DeleteBoard(int64_t boardId, int32_t userId);

  /// [Column Operations]

  /// @brief Creates a column (board admin only)
  std::tuple<nlohmann::json, error> CreateColumn(int64_t boardId,
                                                 const std::string& name,
                                                 int32_t userId);

  /// @brief Renames a column (board admin only)
  std::tuple<nlohmann::json, error> UpdateColumn(int64_t columnId,
                                                 int64_t boardId,
                                                 const std::string& name,
                                                 int32_t userId);

  /// @brief Deletes a column (board admin only)
  error DeleteColumn(int64_t columnId, int64_t boardId, int32_t userId);

  /// [Card Operations]

  /// @brief Creates a card (any board member)
  std::tuple<nlohmann::json, error> CreateCard(
      int64_t columnId, int64_t boardId, const std::string& title,
      const std::string& description, const std::string& priority,
      int64_t deadline, int32_t assigneeId, int32_t creatorId);

  /// @brief Edits card metadata (any board member)
  std::tuple<nlohmann::json, error> UpdateCard(
      int64_t cardId, int64_t boardId, const std::string& title,
      const std::string& description, const std::string& priority,
      int64_t deadline, int32_t assigneeId, int32_t userId);

  /// @brief Moves a card to another column/position (any board member)
  std::tuple<nlohmann::json, error> MoveCard(int64_t cardId, int64_t boardId,
                                             int64_t newColumnId,
                                             int32_t newPosition,
                                             int32_t userId);

  /// @brief Deletes a card (any board member)
  error DeleteCard(int64_t cardId, int64_t boardId, int32_t userId);

  /// @brief Returns all active employees
  std::tuple<nlohmann::json, error> GetEmployees();

  /// [Construction & Destruction]

#pragma region BoardService::Construct

  BoardService(const BoardService&) = delete;
  BoardService& operator=(const BoardService&) = delete;

  explicit BoardService(std::shared_ptr<grpc::Channel> channel);

  ~BoardService() = default;

#pragma endregion

 private:
  /// [Properties]

  /// @brief gRPC stub
  std::unique_ptr<board::BoardService::Stub> stub = nullptr;
};

// ─────────────────────────────────────────────────────────────────────────────
// BoardServiceImpl — gRPC server implementation
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Synchronous gRPC service implementation.
/// Holds a PostgreSQL connection for all board/column/card operations.
///
class BoardServiceImpl final : public board::BoardService::Service {
 public:
  /// [Construction & Destruction]

#pragma region BoardServiceImpl::Construct

  explicit BoardServiceImpl(const std::string& dbConnectionString);

  ~BoardServiceImpl() override = default;

#pragma endregion

  /// @brief Verifies DB connection
  error Init();

  /// [Board RPCs]

  grpc::Status GetBoards(grpc::ServerContext* ctx,
                         const board::GetBoardsRequest* req,
                         board::BoardList* res) override;

  grpc::Status GetBoard(grpc::ServerContext* ctx,
                        const board::GetBoardRequest* req,
                        board::BoardContents* res) override;

  grpc::Status CreateBoard(grpc::ServerContext* ctx,
                           const board::CreateBoardRequest* req,
                           board::BoardResponse* res) override;

  grpc::Status UpdateBoard(grpc::ServerContext* ctx,
                           const board::UpdateBoardRequest* req,
                           board::BoardResponse* res) override;

  grpc::Status DeleteBoard(grpc::ServerContext* ctx,
                           const board::DeleteBoardRequest* req,
                           board::StatusResponse* res) override;

  /// [Column RPCs]

  grpc::Status CreateColumn(grpc::ServerContext* ctx,
                            const board::CreateColumnRequest* req,
                            board::ColumnResponse* res) override;

  grpc::Status UpdateColumn(grpc::ServerContext* ctx,
                            const board::UpdateColumnRequest* req,
                            board::ColumnResponse* res) override;

  grpc::Status DeleteColumn(grpc::ServerContext* ctx,
                            const board::DeleteColumnRequest* req,
                            board::StatusResponse* res) override;

  /// [Card RPCs]

  grpc::Status CreateCard(grpc::ServerContext* ctx,
                          const board::CreateCardRequest* req,
                          board::CardResponse* res) override;

  grpc::Status UpdateCard(grpc::ServerContext* ctx,
                          const board::UpdateCardRequest* req,
                          board::CardResponse* res) override;

  grpc::Status MoveCard(grpc::ServerContext* ctx,
                        const board::MoveCardRequest* req,
                        board::CardResponse* res) override;

  grpc::Status DeleteCard(grpc::ServerContext* ctx,
                          const board::DeleteCardRequest* req,
                          board::StatusResponse* res) override;

  /// [Utility RPCs]

  grpc::Status GetEmployees(grpc::ServerContext* ctx,
                            const board::EmptyRequest* req,
                            board::MemberList* res) override;

 private:
#pragma region BoardServiceImpl::PrivateMethods

  /// @brief Returns true if userId is in member_ids or admin_ids of the board
  bool isMember(int32_t userId, int64_t boardId, pqxx::work& txn);

  /// @brief Returns true if userId is in admin_ids of the board
  bool isAdmin(int32_t userId, int64_t boardId, pqxx::work& txn);

  /// @brief Logs an action to BoardAuditLog
  void logAction(int64_t boardId, int32_t employeeId, const std::string& action,
                 const std::string& entityType, int64_t entityId,
                 const std::string& details, pqxx::work& txn);

  /// @brief Fills a CardInfo proto from a DB row
  void fillCard(board::CardInfo* info, const pqxx::row& row);

  /// @brief Fills a ColumnInfo proto from a DB row
  void fillColumn(board::ColumnInfo* info, const pqxx::row& row);

  /// @brief Fills a BoardInfo proto from a DB row
  void fillBoard(board::BoardInfo* info, const pqxx::row& row);

#pragma endregion

  /// [Properties]

  /// @brief PostgreSQL connection
  std::unique_ptr<pqxx::connection> dbConnection = nullptr;
};

// ─────────────────────────────────────────────────────────────────────────────
// BoardServer — synchronous gRPC server wrapper
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Builds and owns the gRPC server for the board service.
///
class BoardServer {
 public:
  /// [Fabric Methods]

  /// @brief Builds and starts the gRPC server
  static std::tuple<BoardServerPtr, error> Create(
      const std::string& address, const std::string& dbConnectionString);

  /// @brief Blocks until the server shuts down
  void Wait();

  /// @brief Gracefully stops the server
  void Shutdown();

  /// [Construction & Destruction]

#pragma region BoardServer::Construct

  BoardServer(const BoardServer&) = delete;
  BoardServer& operator=(const BoardServer&) = delete;

  ~BoardServer() = default;

#pragma endregion

 private:
  BoardServer() = default;

  /// [Properties]

  /// @brief Service implementation
  std::unique_ptr<BoardServiceImpl> serviceImpl = nullptr;

  /// @brief gRPC server
  std::unique_ptr<grpc::Server> server = nullptr;
};

// ── Free function
// ─────────────────────────────────────────────────────────────

/// @brief Starts the board server and blocks until shutdownFlag is set
error RunBoardServer(const std::string& address,
                     const std::string& dbConnectionString,
                     const std::atomic<bool>& shutdownFlag);

}  // namespace boardSvc
