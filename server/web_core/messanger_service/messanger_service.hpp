#pragma once

#include <errors/errors.hpp>
#include <grpcpp/grpcpp.h>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "messanger.grpc.pb.h"

// ── Namespace: messenger (HTTP → gRPC bridge) ──────────────────────────────────

namespace messenger
{

// Forward declarations
class MessengerService;

// Type aliases
using MessengerServicePtr = std::shared_ptr<MessengerService>;

/// @brief Errors specific to MessengerService
namespace ErrorTypes
{
inline const auto SenderNotFound   = errors::New("Sender not found in Employees");
inline const auto ChatNotFound     = errors::New("Chat not found");
inline const auto TextTooLong      = errors::New("Message text is too long");
inline const auto FilePathTooLong  = errors::New("Attached file path exceeds 1024 characters");
inline const auto DatabaseFailed   = errors::New("Database query failed");
inline const auto GrpcFailed       = errors::New("gRPC call failed");
}  // namespace ErrorTypes

///
/// @brief
/// MessengerService is an HTTP-side bridge that translates JSON requests
/// from the web layer into gRPC calls to the MessangerServiceImpl.
/// It owns the gRPC channel and stub.
///
class MessengerService
{
public:
    /// [Fabric Methods]

    /// @brief Creates MessengerService connected to the given gRPC address
    static std::tuple<MessengerServicePtr, error> Create(const std::string & grpcAddress);

    /// [Message Operations]

    /// @brief Sends a message. JSON must contain:
    ///        sender_id (int), chat_id (int), text_content (str, optional),
    ///        attached_file_path (str, optional, max 1024 chars)
    /// @return [message_id, sent_at unix ts, error]
    std::tuple<int64_t, int64_t, error> SendMessage(const nlohmann::json & body);

    /// @brief Loads chat history for a given chat.
    /// @param chatId           Target chat
    /// @param limit            Max messages to return
    /// @param offset           Row offset (classic pagination)
    /// @param afterMessageId   Return only messages with message_id > N (polling)
    /// @return [JSON array of messages, error]
    std::tuple<nlohmann::json, error> GetHistory(int32_t chatId,
                                                  int32_t limit,
                                                  int32_t offset,
                                                  int64_t afterMessageId);

    /// [Construction & Destruction]

#pragma region MessengerService::Construct

    /// @brief Copy constructor is deleted
    MessengerService(const MessengerService &) = delete;
    /// @brief Copy operator is deleted
    MessengerService & operator=(const MessengerService &) = delete;

    /// @brief Config for construction
    struct Config {
        std::string grpcAddress;
    };

    /// @brief Constructor — use Create() instead
    explicit MessengerService(const Config & config);

    /// @brief Destructor
    ~MessengerService();

#pragma endregion

private:
#pragma region MessengerService::PrivateMethods

    /// [Validation]

    /// @brief Validates JSON payload for SendMessage
    error validateSendPayload(const nlohmann::json & body);

    /// [gRPC Helpers]

    /// @brief Builds ChatMessage proto from validated JSON
    error buildProtoMessage(const nlohmann::json & body, ChatMessage & outMsg);

    /// @brief Converts ChatMessage proto to JSON object for HTTP response
    static nlohmann::json protoToJson(const ChatMessage & msg);

#pragma endregion

    /// [Properties]

    /// @brief gRPC channel to MessangerServiceImpl
    std::shared_ptr<grpc::Channel> channel = nullptr;
    /// @brief gRPC stub
    std::unique_ptr<messanger::MessangerService::Stub> stub = nullptr;
    /// @brief Resolved gRPC address (e.g. "localhost:50051")
    std::string grpcAddress;
};

}  // namespace messenger


// ── gRPC server-side implementation ───────────────────────────────────────────

///
/// @brief
/// MessangerServiceImpl runs as a gRPC server.
/// It maps incoming ChatMessage RPCs to INSERT/SELECT queries
/// on the real PostgreSQL schema (Messages, Employees, Departments).
///
/// DB schema key facts:
///   Messages.message_id  BIGSERIAL PK
///   Messages.sender_id   INT FK → Employees(employee_id)
///   Messages.text_content TEXT
///   Messages.attached_file_path VARCHAR(1024)   ← single file per message
///   Messages.sent_at     TIMESTAMP DEFAULT NOW()
///
class MessangerServiceImpl final : public messanger::MessangerService::Service
{
public:
    /// @brief Handles RPC: insert one row into Messages
    grpc::Status SendMessage(grpc::ServerContext * context,
                             const ChatMessage * request,
                             SendMessageResponse * response) override;

    /// @brief Handles RPC: SELECT from Messages JOIN Employees JOIN Departments
    grpc::Status GetChatHistory(grpc::ServerContext * context,
                                const GetChatHistoryRequest * request,
                                GetChatHistoryResponse * response) override;

private:
    /// @brief Validates ChatMessage fields before INSERT
    error validateMessage(const ChatMessage * msg) const;

    /// @brief INSERT into Messages, returns assigned message_id and sent_at
    error saveMessageToDb(const ChatMessage * msg,
                          int64_t * outMessageId,
                          int64_t * outSentAt) const;

    /// @brief SELECT history with JOIN on Employees + EmployeeDepartments + Departments
    error loadHistoryFromDb(int32_t chatId,
                            int32_t limit,
                            int32_t offset,
                            int64_t afterMessageId,
                            std::vector<ChatMessage> * messages) const;
};

/// @brief Starts the gRPC messenger server (blocking call)
error RunMessengerServer(const std::string & serverAddress);
