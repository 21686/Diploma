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

/// @brief Ошибки сервиса мессенджера
namespace ErrorTypes {
inline const auto InvalidSender = errors::New("sender_id must be positive");
inline const auto InvalidChat = errors::New("chat_id must be positive");
inline const auto EmptyMessage =
    errors::New("Message must have text or attachment");
inline const auto ServerNotBuilt = errors::New("Failed to build gRPC server");
inline const auto NullPointer = errors::New("Null pointer argument");
}  // namespace ErrorTypes

// ─────────────────────────────────────────────────────────────────────────────
// MessengerService — gRPC-клиент (используется веб-сервером)
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Клиентская обёртка над gRPC-сервисом мессенджера.
/// Открывает соединение с gRPC-сервером и предоставляет методы
/// отправки сообщений и получения истории чата.
///
class MessengerService {
 public:
  /// [Configuration]

  struct Config {
    /// @brief Адрес gRPC-сервера (например "localhost:50051").
    std::string grpcAddress;
    /// @brief Строка подключения к PostgreSQL. Используется для прямых
    /// DB-операций (например, редактирование сообщения): иначе для нового
    /// RPC пришлось бы менять протокол и перегенерировать proto-файлы.
    std::string dbConnectionString;
  };

  /// [Fabric Methods]

  /// @brief Создаёт и инициализирует MessengerService.
  /// @param grpcAddress Адрес messenger-gRPC-сервера.
  /// @param dbConfigPath Путь к db_config.json — нужен для прямых DB-вызовов
  ///                    (EditMessage и т.п.). Может быть пустым, тогда такие
  ///                    методы вернут ошибку «DB connection not configured».
  static std::tuple<MessengerServicePtr, error> Create(
      const std::string& grpcAddress,
      const std::string& dbConfigPath = "");

  /// [Public Methods]

  /// @brief Отправляет сообщение в чат
  ///        Возвращает (messageId, sentAtTimestamp, error)
  std::tuple<int64_t, int64_t, error> SendMessage(const nlohmann::json& body);

  /// @brief Получает историю чата
  ///        Возвращает (массив сообщений JSON, error)
  std::tuple<nlohmann::json, error> GetHistory(int32_t chatId, int32_t limit,
                                               int32_t offset,
                                               int64_t afterMessageId);

  /// @brief Редактирует текст ранее отправленного сообщения.
  ///        Разрешено только автору и только в течение 30 минут с момента
  ///        отправки. Обновляет text_content и проставляет edited_at = now().
  /// @return (edited_at_epoch, error). edited_at_epoch = 0 при ошибке.
  std::tuple<int64_t, error> EditMessage(int64_t messageId, int32_t userId,
                                         const std::string& newText);

  /// [Construction & Destruction]

#pragma region MessengerService::Construct

  MessengerService(const MessengerService&) = delete;
  MessengerService& operator=(const MessengerService&) = delete;

  explicit MessengerService(const Config& config);
  ~MessengerService();

#pragma endregion

 private:
#pragma region MessengerService::PrivateMethods

  /// @brief Валидирует payload отправки сообщения
  error validateSendPayload(const nlohmann::json& body);

  /// @brief Строит protobuf ChatMessage из JSON
  error buildProtoMessage(const nlohmann::json& body, ChatMessage& outMsg);

  /// @brief Конвертирует protobuf ChatMessage в JSON
  static nlohmann::json protoToJson(const ChatMessage& msg);

#pragma endregion

  /// [Properties]

  std::string grpcAddress;                       ///< Адрес gRPC-сервера
  std::string dbConnectionString;                ///< Строка подключения к БД
  std::shared_ptr<grpc::Channel> channel;        ///< gRPC-канал
  std::unique_ptr<messengerService::Stub> stub;  ///< gRPC-стаб
};

// ─────────────────────────────────────────────────────────────────────────────
// ICallState — базовый класс для состояния одного async RPC-вызова
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Базовый класс для всех async call states
class ICallState {
 public:
  virtual ~ICallState() = default;

  /// @brief Вызывается рабочим потоком при получении тега из CQ.
  ///        Возвращает false когда вызов завершён и объект можно удалить.
  virtual bool Proceed(bool ok) = 0;
};

// ─────────────────────────────────────────────────────────────────────────────
// SendMessageCallState — async обработка SendMessage RPC
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Обрабатывает один async SendMessage RPC.
/// Lifecycle: REQUEST → FINISH
///
class SendMessageCallState final : public ICallState {
 public:
  /// @brief Фаза вызова
  enum class Phase {
    request,  ///< Ожидание запроса от клиента
    finish    ///< Ответ отправлен, вызов завершён
  };

  /// @brief Конструктор — немедленно регистрируется в CQ
  explicit SendMessageCallState(messengerService::AsyncService* asyncService,
                                grpc::ServerCompletionQueue* completionQueue,
                                std::string dbConnectionString);

  /// @brief Вызывается рабочим потоком при каждом событии CQ
  bool Proceed(bool ok) override;

 private:
  /// @brief Валидирует поля входящего ChatMessage
  error validateRequest() const;

  /// @brief Сохраняет сообщение в БД (PostgreSQL)
  error saveToDb(int64_t* outMessageId, int64_t* outSentAt) const;

  /// [Properties]

  /// @brief Async service stub (не владеет)
  messengerService::AsyncService* asyncService = nullptr;
  /// @brief Completion queue (не владеет)
  grpc::ServerCompletionQueue* completionQueue = nullptr;
  /// @brief Строка подключения к PostgreSQL
  std::string dbConnectionString;
  /// @brief gRPC server context
  grpc::ServerContext context;
  /// @brief Входящий запрос
  ChatMessage request;
  /// @brief Исходящий ответ
  SendMessageResponse response;
  /// @brief Async responder
  grpc::ServerAsyncResponseWriter<SendMessageResponse> responder;
  /// @brief Текущая фаза
  Phase phase = Phase::request;
};

// ─────────────────────────────────────────────────────────────────────────────
// GetChatHistoryCallState — async обработка GetChatHistory RPC
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Обрабатывает один async GetChatHistory RPC.
///
class GetChatHistoryCallState final : public ICallState {
 public:
  /// @brief Фаза вызова
  enum class Phase { request, finish };

  /// @brief Конструктор — немедленно регистрируется в CQ
  explicit GetChatHistoryCallState(messengerService::AsyncService* asyncService,
                                   grpc::ServerCompletionQueue* completionQueue,
                                   std::string dbConnectionString);

  /// @brief Вызывается рабочим потоком при каждом событии CQ
  bool Proceed(bool ok) override;

 private:
  /// @brief Загружает историю чата из БД
  error loadFromDb(std::vector<ChatMessage>* messages) const;

  /// [Properties]

  /// @brief Async service stub (не владеет)
  messengerService::AsyncService* asyncService = nullptr;
  /// @brief Completion queue (не владеет)
  grpc::ServerCompletionQueue* completionQueue = nullptr;
  /// @brief Строка подключения к PostgreSQL
  std::string dbConnectionString;
  /// @brief gRPC server context
  grpc::ServerContext context;
  /// @brief Входящий запрос
  GetChatHistoryRequest request;
  /// @brief Исходящий ответ
  GetChatHistoryResponse response;
  /// @brief Async responder
  grpc::ServerAsyncResponseWriter<GetChatHistoryResponse> responder;
  /// @brief Текущая фаза
  Phase phase = Phase::request;
};

// ─────────────────────────────────────────────────────────────────────────────
// AsyncMessengerServer — gRPC-сервер с async CompletionQueue
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Async gRPC-сервер мессенджера.
///
/// Архитектура:
///   - Один CompletionQueue на все рабочие потоки
///   - Каждый входящий RPC создаёт новый объект CallState (тег в CQ)
///   - Рабочие потоки извлекают теги из CQ и вызывают Proceed()
///   - После взятия вызова сразу регистрируется новый CallState
///     того же типа для принятия следующего запроса
///
class AsyncMessengerServer {
 public:
  /// [Fabric Methods]

  /// @brief Создаёт и запускает async gRPC-сервер
  static std::tuple<AsyncMessengerServerPtr, error> Create(
      const std::string& address, int workerThreadCount,
      const std::string& dbConnectionString);

  /// [Server Control]

  /// @brief Блокирует вызывающий поток до вызова Shutdown()
  void Wait();

  /// @brief Дренирует CQ и останавливает рабочие потоки
  void Shutdown();

  /// [Construction & Destruction]

#pragma region AsyncMessengerServer::Construct

  AsyncMessengerServer(const AsyncMessengerServer&) = delete;
  AsyncMessengerServer& operator=(const AsyncMessengerServer&) = delete;

  struct Config {
    std::string address;
    int workerThreadCount = 2;
    std::string dbConnectionString;
  };

  explicit AsyncMessengerServer(const Config& config);
  ~AsyncMessengerServer();

#pragma endregion

 private:
#pragma region AsyncMessengerServer::PrivateMethods

  /// @brief Функция рабочего потока: извлекает теги из CQ и диспетчеризует их
  void workerLoop();

  /// @brief Строит gRPC-сервер и запускает рабочие потоки
  error start();

#pragma endregion

  /// [Properties]

  /// @brief Конфигурация сервера
  Config config;
  /// @brief Async service (регистрируется в builder)
  messengerService::AsyncService asyncService;
  /// @brief Completion queue — центральная точка диспетчеризации async-событий
  std::unique_ptr<grpc::ServerCompletionQueue> completionQueue;
  /// @brief Сам gRPC-сервер
  std::unique_ptr<grpc::Server> server;
  /// @brief Рабочие потоки, читающие из CQ
  std::vector<std::thread> workerThreads;
  /// @brief true после вызова Shutdown()
  std::atomic<bool> stopped = false;
};

///
/// @brief Удобная обёртка: создаёт сервер и блокирует до установки shutdownFlag
///
error RunAsyncMessengerServer(const std::string& address, int workerThreadCount,
                              const std::string& dbConnectionString,
                              const std::atomic<bool>& shutdownFlag);

}  // namespace messenger