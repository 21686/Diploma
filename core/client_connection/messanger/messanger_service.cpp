#include "messanger_service.hpp"

#include <grpcpp/server.h>
#include <grpcpp/server_builder.h>

#include <string>
#include <vector>

// --- Constants ---
const int maxMessageTextLength = 10000;
const int maxAttachedFiles = 10;
const int defaultMessageIdForStub =
    12345;  // заменить на реальный INSERT + last_id

// --- Implementation of service methods ---

grpc::Status MessangerServiceImpl::SendMessage(grpc::ServerContext* /*context*/,
                                               const ChatMessage* request,
                                               SendMessageResponse* response) {
  if (request == nullptr || response == nullptr) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "null request or response");
  }

  auto err = validateMessage(request);
  if (err) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT, err->What());
  }

  int32_t messageId = 0;
  err = saveMessageToDb(request, &messageId);
  if (err) {
    return grpc::Status(grpc::StatusCode::INTERNAL, err->What());
  }

  response->set_message_id(messageId);
  response->set_timestamp(static_cast<int64_t>(std::time(nullptr)));
  return grpc::Status::OK;
}

grpc::Status MessangerServiceImpl::GetChatHistory(
    grpc::ServerContext* /*context*/, const GetChatHistoryRequest* request,
    GetChatHistoryResponse* response) {
  if (request == nullptr || response == nullptr) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "null request or response");
  }

  if (request->chat_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT, "invalid chat_id");
  }

  const int32_t limit = request->limit() > 0 ? request->limit() : 50;
  const int32_t offset = request->offset() >= 0 ? request->offset() : 0;

  std::vector<ChatMessage> messages;
  auto err =
      loadChatHistoryFromDb(request->chat_id(), limit, offset, &messages);
  if (err) {
    return grpc::Status(grpc::StatusCode::INTERNAL, err->What());
  }

  for (const auto& msg : messages) {
    *response->add_messages() = msg;
  }

  return grpc::Status::OK;
}

// --- Private helpers ---

error MessangerServiceImpl::validateMessage(const ChatMessage* msg) const {
  if (msg->sender_id() <= 0) {
    return errors::New("sender_id must be positive");
  }
  if (msg->sender_name().empty()) {
    return errors::New("sender_name is required");
  }
  if (msg->chat_id() <= 0) {
    return errors::New("chat_id must be positive");
  }
  if (msg->text().size() > static_cast<size_t>(maxMessageTextLength)) {
    return errors::Errorf("text too long (max {} chars)", maxMessageTextLength);
  }
  if (static_cast<int>(msg->attached_files_size()) > maxAttachedFiles) {
    return errors::Errorf("too many attached files (max {})", maxAttachedFiles);
  }
  // Дополнительно: можно проверить MIME-типы или расширения
  return nullptr;
}

error MessangerServiceImpl::saveMessageToDb(const ChatMessage* /*msg*/,
                                            int32_t* outMessageId) const {
  // TODO: Реализовать запись в SQLite/PostgreSQL
  // Пример: INSERT INTO Messages (...) VALUES (...); SELECT
  // last_insert_rowid();
  if (outMessageId == nullptr) {
    return errors::New("outMessageId is null");
  }
  *outMessageId = defaultMessageIdForStub;  // временная заглушка
  return nullptr;
}

error MessangerServiceImpl::loadChatHistoryFromDb(
    int32_t /*chatId*/, int32_t /*limit*/, int32_t /*offset*/,
    std::vector<ChatMessage>* messages) const {
  if (messages == nullptr) {
    return errors::New("messages output vector is null");
  }

  // TODO: Реализовать SELECT FROM Messages WHERE chat_id = ? ORDER BY timestamp
  // DESC LIMIT ... Пока возвращаем пустую историю
  messages->clear();
  return nullptr;
}

// --- Public runner ---

error RunMessangerServer(const std::string& serverAddress) {
  if (serverAddress.empty()) {
    return errors::New("server address is empty");
  }

  MessangerServiceImpl service;
  grpc::ServerBuilder builder;
  builder.AddListeningPort(serverAddress, grpc::InsecureServerCredentials());
  builder.RegisterService(&service);

  auto server = builder.BuildAndStart();
  if (!server) {
    return errors::New("failed to start gRPC server");
  }

  std::println("✅ Messanger gRPC server listening on {}", serverAddress);
  server->Wait();  // блокирующий вызов
  return nullptr;
}