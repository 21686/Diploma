#pragma once
#ifndef MESSANGER_SERVICE_HPP
#define MESSANGER_SERVICE_HPP

#include <grpcpp/grpcpp.h>

#include <memory>

#include "errors.hpp"
#include "messanger.grpc.pb.h"  // сгенерирован protobuf

// Forward declarations
namespace grpc {
class ServerContext;
class ServerWriter;
}  // namespace grpc

using namespace messanger;

class MessangerServiceImpl final : public MessangerService::Service {
 public:
  /**
   * @brief Отправка нового сообщения в чат.
   */
  grpc::Status SendMessage(grpc::ServerContext* context,
                           const ChatMessage* request,
                           SendMessageResponse* response) override;

  /**
   * @brief Получение истории чата.
   */
  grpc::Status GetChatHistory(grpc::ServerContext* context,
                              const GetChatHistoryRequest* request,
                              GetChatHistoryResponse* response) override;

 private:
  /**
   * @brief Валидация входящего сообщения.
   */
  error validateMessage(const ChatMessage* msg) const;

  /**
   * @brief Сохранение сообщения в БД (заглушка).
   * В реальной реализации — вызов SQL-слоя.
   */
  error saveMessageToDb(const ChatMessage* msg, int32_t* outMessageId) const;

  /**
   * @brief Загрузка истории из БД (заглушка).
   */
  error loadChatHistoryFromDb(int32_t chatId, int32_t limit, int32_t offset,
                              std::vector<ChatMessage>* messages) const;
};

/**
 * @brief Запускает gRPC-сервер мессенджера.
 * @param serverAddress адрес вида "0.0.0.0:50051"
 */
error RunMessangerServer(const std::string& serverAddress);

#endif  // MESSANGER_SERVICE_HPP