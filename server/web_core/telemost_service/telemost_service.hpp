#pragma once

#include <grpcpp/grpcpp.h>
#include <grpcpp/server_builder.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "errors/errors.hpp"
#include "kvalog/kvalog.hpp"
#include "telemost/telemost.grpc.pb.h"
#include "telemost/telemost.pb.h"

namespace teleMostSvc {

// Forward declarations
class TeleMostService;
class TeleMostServer;
class TeleMostServiceImpl;

// Type aliases
using TeleMostServicePtr = std::shared_ptr<TeleMostService>;
using TeleMostServerPtr  = std::shared_ptr<TeleMostServer>;

// ─────────────────────────────────────────────────────────────────────────────
// TeleMostService — gRPC client (used by RequestRouter)
// ─────────────────────────────────────────────────────────────────────────────

class TeleMostService {
 public:
  static std::tuple<TeleMostServicePtr, error> Create(
      const std::string& grpcAddress);

  /// Creates a room, returns room_id
  std::tuple<nlohmann::json, error> CreateRoom(int32_t userId);

  /// Joins existing room, returns participant list
  std::tuple<nlohmann::json, error> JoinRoom(const std::string& roomId,
                                             int32_t userId);

  /// Sends a signal to to_user_id (0 = broadcast to all peers in room)
  error SendSignal(const std::string& roomId, int32_t fromUserId,
                   int32_t toUserId, const std::string& type,
                   const std::string& payload);

  /// Returns and clears pending signals for user_id
  std::tuple<nlohmann::json, error> GetSignals(int32_t userId);

  /// Returns room info
  std::tuple<nlohmann::json, error> GetRoom(const std::string& roomId);

  /// Removes user from room and notifies peers
  error CloseRoom(const std::string& roomId, int32_t userId);

#pragma region TeleMostService::Construct
  TeleMostService(const TeleMostService&) = delete;
  TeleMostService& operator=(const TeleMostService&) = delete;
  explicit TeleMostService(std::shared_ptr<grpc::Channel> channel);
  ~TeleMostService() = default;
#pragma endregion

 private:
  std::unique_ptr<telemost::TeleMostService::Stub> stub_;
};

// ─────────────────────────────────────────────────────────────────────────────
// TeleMostServiceImpl — gRPC server implementation (in-memory signaling)
// ─────────────────────────────────────────────────────────────────────────────

class TeleMostServiceImpl final : public telemost::TeleMostService::Service {
 public:
  TeleMostServiceImpl() = default;
  ~TeleMostServiceImpl() override = default;

  grpc::Status CreateRoom(grpc::ServerContext* ctx,
                          const telemost::CreateRoomRequest* req,
                          telemost::RoomResponse* res) override;

  grpc::Status JoinRoom(grpc::ServerContext* ctx,
                        const telemost::JoinRoomRequest* req,
                        telemost::RoomResponse* res) override;

  grpc::Status SendSignal(grpc::ServerContext* ctx,
                          const telemost::SendSignalRequest* req,
                          telemost::StatusResponse* res) override;

  grpc::Status GetSignals(grpc::ServerContext* ctx,
                          const telemost::GetSignalsRequest* req,
                          telemost::SignalList* res) override;

  grpc::Status GetRoom(grpc::ServerContext* ctx,
                       const telemost::GetRoomRequest* req,
                       telemost::RoomResponse* res) override;

  grpc::Status CloseRoom(grpc::ServerContext* ctx,
                         const telemost::CloseRoomRequest* req,
                         telemost::StatusResponse* res) override;

 private:
  struct Room {
    std::string room_id;
    int32_t     creator_id{};
    std::vector<int32_t> participant_ids;
    int64_t created_at{};
  };

  // Signal pending delivery to a user
  struct PendingSignal {
    std::string room_id;
    int32_t     from_user_id{};
    std::string type;
    std::string payload;
    int64_t     sent_at{};
  };

  static std::string generateRoomId();
  static int64_t     nowUnix();

  std::mutex mtx_;
  std::unordered_map<std::string, Room>                   rooms_;
  std::unordered_map<int32_t, std::vector<PendingSignal>> signalQueues_;
};

// ─────────────────────────────────────────────────────────────────────────────
// TeleMostServer
// ─────────────────────────────────────────────────────────────────────────────

class TeleMostServer {
 public:
  static std::tuple<TeleMostServerPtr, error> Create(
      const std::string& address);

  void Wait();
  void Shutdown();

  TeleMostServer(const TeleMostServer&) = delete;
  TeleMostServer& operator=(const TeleMostServer&) = delete;
  ~TeleMostServer() = default;

 private:
  TeleMostServer() = default;
  std::unique_ptr<TeleMostServiceImpl> serviceImpl_;
  std::unique_ptr<grpc::Server>        server_;
};

// ── Free function ─────────────────────────────────────────────────────────────

error RunTeleMostServer(const std::string& address,
                        const std::atomic<bool>& shutdownFlag);

}  // namespace teleMostSvc
