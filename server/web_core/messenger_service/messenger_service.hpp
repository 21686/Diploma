#pragma once

#include <grpcpp/alarm.h>
#include <grpcpp/grpcpp.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "errors/errors.hpp"
#include "messenger/messenger.grpc.pb.h"
#include "messenger/messenger.pb.h"

namespace messenger {

// Forward declarations
class MessengerService;
class AsyncMessengerServer;

// Type aliases
using MessengerServicePtr = std::shared_ptr<MessengerService>;
using AsyncMessengerServerPtr = std::shared_ptr<AsyncMessengerServer>;

/// @brief Errors specific to the messenger service
namespace ErrorTypes {
inline const auto InvalidSender = errors::New("sender_id must be positive");
inline const auto InvalidChat = errors::New("chat_id must be positive");
inline const auto EmptyMessage =
    errors::New("Message must have text or attachment");
inline const auto ServerNotBuilt = errors::New("Failed to build gRPC server");
inline const auto NullPointer = errors::New("Null pointer argument");
}  // namespace ErrorTypes

// ─────────────────────────────────────────────────────────────────────────────
// MessengerService — gRPC client wrapper for messenger service
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Client-side wrapper for the messenger gRPC service.
/// Opens a connection to a remote gRPC server and provides methods
/// to send messages and retrieve chat history.
///
class MessengerService {
 public:
  /// [Configuration]

  struct Config {
    std::string grpcAddress;  ///< gRPC server address (e.g., "localhost:50051")
  };

  /// [Fabric Methods]

  /// @brief Factory method to create and initialize a MessengerService
  ///        Returns tuple of (service, error)
  static std::tuple<MessengerServicePtr, error> Create(
      const std::string& grpcAddress);

  /// [Public Methods]

  /// @brief Send a message to a chat
  ///        Returns tuple of (messageId, sentAtTimestamp, error)
  std::tuple<int64_t, int64_t, error> SendMessage(const nlohmann::json& body);

  /// @brief Retrieve chat history
  ///        Returns tuple of (messagesJsonArray, error)
  std::tuple<nlohmann::json, error> GetHistory(int32_t chatId, int32_t limit,
                                               int32_t offset,
                                               int64_t afterMessageId);

  /// [Construction & Destruction]

#pragma region MessengerService::Construct

  MessengerService(const MessengerService&) = delete;
  MessengerService& operator=(const MessengerService&) = delete;

  explicit MessengerService(const Config& config);
  ~MessengerService();

#pragma endregion

 private:
#pragma region MessengerService::PrivateMethods

  /// @brief Validate send message payload from JSON
  error validateSendPayload(const nlohmann::json& body);

  /// @brief Build protobuf ChatMessage from JSON payload
  error buildProtoMessage(const nlohmann::json& body, ChatMessage& outMsg);

  /// @brief Convert protobuf ChatMessage to JSON
  static nlohmann::json protoToJson(const ChatMessage& msg);

#pragma endregion

  /// [Properties]

  std::string grpcAddress;                 ///< Target gRPC server address
  std::shared_ptr<grpc::Channel> channel;  ///< gRPC channel to server
  std::unique_ptr<messengerService::Stub>
      stub;  ///< gRPC stub for RemoteProcedureCalls
};

// ─────────────────────────────────────────────────────────────────────────────
// CallState — состояние одного async RPC-вызова
// Каждый входящий запрос от клиента — это отдельный объект CallState.
// CompletionQueue возвращает указатель на него как тег (tag).
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Base class for all async call states
class ICallState {
 public:
  virtual ~ICallState() = default;

  /// @brief Called by the worker thread when CQ returns this tag.
  ///        Returns false when the call is finished and should be deleted.
  virtual bool Proceed(bool ok) = 0;
};

// ─────────────────────────────────────────────────────────────────────────────
// SendMessageCallState — async обработка одного SendMessage RPC
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Handles one async SendMessage RPC.
/// Lifecycle: REQUEST → PROCESSING → FINISH
///
class SendMessageCallState final : public ICallState {
 public:
  /// @brief Phase of this call
  enum class Phase {
    request,  ///< Waiting for a new RPC request from client
    finish    ///< Response sent, call is done
  };

  /// @brief Constructor — registers itself with the CQ immediately
  explicit SendMessageCallState(messengerService::AsyncService* asyncService,
                                grpc::ServerCompletionQueue* completionQueue);

  /// @brief Called by worker thread on each CQ event
  bool Proceed(bool ok) override;

 private:
  /// @brief Validates incoming ChatMessage fields
  error validateRequest() const;

  /// @brief Saves message to DB (stub — replace with real pqxx logic)
  error saveToDb(int64_t* outMessageId, int64_t* outSentAt) const;

  /// [Properties]

  /// @brief Async service stub (not owned)
  messengerService::AsyncService* asyncService = nullptr;
  /// @brief Completion queue (not owned)
  grpc::ServerCompletionQueue* completionQueue = nullptr;
  /// @brief gRPC server context for this call
  grpc::ServerContext context;
  /// @brief Incoming request
  ChatMessage request;
  /// @brief Outgoing response
  SendMessageResponse response;
  /// @brief Async responder
  grpc::ServerAsyncResponseWriter<SendMessageResponse> responder;
  /// @brief Current phase of the call
  Phase phase = Phase::request;
};

// ─────────────────────────────────────────────────────────────────────────────
// GetChatHistoryCallState — async обработка одного GetChatHistory RPC
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Handles one async GetChatHistory RPC.
///
class GetChatHistoryCallState final : public ICallState {
 public:
  /// @brief Phase of this call
  enum class Phase { request, finish };

  /// @brief Constructor — registers itself with the CQ immediately
  explicit GetChatHistoryCallState(
      messengerService::AsyncService* asyncService,
      grpc::ServerCompletionQueue* completionQueue);

  /// @brief Called by worker thread on each CQ event
  bool Proceed(bool ok) override;

 private:
  /// @brief Loads chat history from DB (stub — replace with real pqxx logic)
  error loadFromDb(std::vector<ChatMessage>* messages) const;

  /// [Properties]

  /// @brief Async service stub (not owned)
  messengerService::AsyncService* asyncService = nullptr;
  /// @brief Completion queue (not owned)
  grpc::ServerCompletionQueue* completionQueue = nullptr;
  /// @brief gRPC server context for this call
  grpc::ServerContext context;
  /// @brief Incoming request
  GetChatHistoryRequest request;
  /// @brief Outgoing response
  GetChatHistoryResponse response;
  /// @brief Async responder
  grpc::ServerAsyncResponseWriter<GetChatHistoryResponse> responder;
  /// @brief Current phase of the call
  Phase phase = Phase::request;
};

// ─────────────────────────────────────────────────────────────────────────────
// AsyncMessengerServer — gRPC-сервер с async CompletionQueue
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Async gRPC server for the messenger service.
///
/// Architecture:
///   - One CompletionQueue shared by all worker threads
///   - Each incoming RPC creates a new CallState object (tag in the CQ)
///   - Worker threads pick up tags from the CQ and call Proceed()
///   - Immediately after picking up a call a new CallState is registered
///     so the server can accept the next request of the same type
///
class AsyncMessengerServer {
 public:
  /// [Fabric Methods]

  /// @brief Creates and starts the async gRPC server
  static std::tuple<AsyncMessengerServerPtr, error> Create(
      const std::string& address, int workerThreadCount);

  /// [Server Control]

  /// @brief Blocks the calling thread until Shutdown() is called
  void Wait();

  /// @brief Drains the CQ and stops worker threads
  void Shutdown();

  /// [Construction & Destruction]

#pragma region AsyncMessengerServer::Construct

  AsyncMessengerServer(const AsyncMessengerServer&) = delete;
  AsyncMessengerServer& operator=(const AsyncMessengerServer&) = delete;

  struct Config {
    std::string address;
    int workerThreadCount = 2;
  };

  explicit AsyncMessengerServer(const Config& config);
  ~AsyncMessengerServer();

#pragma endregion

 private:
#pragma region AsyncMessengerServer::PrivateMethods

  /// [Worker]

  /// @brief Thread function: pulls tags from CQ and dispatches them
  void workerLoop();

  /// [Startup]

  /// @brief Builds the gRPC server and starts CQ worker threads
  error start();

#pragma endregion

  /// [Properties]

  /// @brief Server config
  Config config;
  /// @brief Async service implementation (registered with the builder)
  messengerService::AsyncService asyncService;
  /// @brief Completion queue — central dispatch point for async events
  std::unique_ptr<grpc::ServerCompletionQueue> completionQueue;
  /// @brief The actual gRPC server
  std::unique_ptr<grpc::Server> server;
  /// @brief Worker threads pulling from the CQ
  std::vector<std::thread> workerThreads;
  /// @brief True after Shutdown() is called
  std::atomic<bool> stopped = false;
};

/// @brief Convenience wrapper: creates and blocks until shutdown flag is set
error RunAsyncMessengerServer(const std::string& address, int workerThreadCount,
                              const std::atomic<bool>& shutdownFlag);

}  // namespace messenger