#include "messenger_service.hpp"

#include <grpcpp/server_builder.h>

#include <chrono>
#include <pqxx/pqxx>
#include <print>

namespace messenger {

// ═════════════════════════════════════════════════════════════════════════════
// MessengerService — gRPC-клиент
// ═════════════════════════════════════════════════════════════════════════════

std::tuple<MessengerServicePtr, error> MessengerService::Create(
    const std::string& grpcAddress) {
  if (grpcAddress.empty()) {
    return {nullptr, errors::New("gRPC address must not be empty")};
  }
  const auto config = Config{.grpcAddress = grpcAddress};
  const auto service = std::make_shared<MessengerService>(config);
  return {service, nullptr};
}

MessengerService::MessengerService(const Config& config)
    : grpcAddress(config.grpcAddress) {
  this->channel = grpc::CreateChannel(this->grpcAddress,
                                      grpc::InsecureChannelCredentials());
  this->stub = messengerService::NewStub(this->channel);
}

MessengerService::~MessengerService() = default;

// ── Приватные хелперы ────────────────────────────────────────────────────────

error MessengerService::validateSendPayload(const nlohmann::json& body) {
  if (!body.contains("sender_id") || !body["sender_id"].is_number_integer()) {
    return ErrorTypes::InvalidSender;
  }
  if (!body.contains("chat_id") || !body["chat_id"].is_number_integer()) {
    return ErrorTypes::InvalidChat;
  }

  const auto senderId = body["sender_id"].get<int32_t>();
  const auto chatId = body["chat_id"].get<int32_t>();

  if (senderId <= 0) {
    return ErrorTypes::InvalidSender;
  }
  if (chatId <= 0) {
    return ErrorTypes::InvalidChat;
  }

  const auto hasText = body.contains("text_content") &&
                       body["text_content"].is_string() &&
                       !body["text_content"].get<std::string>().empty();

  const auto hasFile = body.contains("attached_file_path") &&
                       body["attached_file_path"].is_string() &&
                       !body["attached_file_path"].get<std::string>().empty();

  if (!hasText && !hasFile) {
    return ErrorTypes::EmptyMessage;
  }

  return nullptr;
}

error MessengerService::buildProtoMessage(const nlohmann::json& body,
                                          ChatMessage& outMsg) {
  outMsg.set_sender_id(body["sender_id"].get<int32_t>());
  outMsg.set_chat_id(body["chat_id"].get<int32_t>());

  if (body.contains("text_content") && body["text_content"].is_string()) {
    outMsg.set_text_content(body["text_content"].get<std::string>());
  }
  if (body.contains("attached_file_path") &&
      body["attached_file_path"].is_string()) {
    outMsg.set_attached_file_path(
        body["attached_file_path"].get<std::string>());
  }
  return nullptr;
}

nlohmann::json MessengerService::protoToJson(const ChatMessage& msg) {
  nlohmann::json entry;
  entry["message_id"] = msg.message_id();
  entry["sender_id"] = msg.sender_id();
  entry["sender_name"] = msg.sender_name();
  entry["department"] = msg.department();
  entry["chat_id"] = msg.chat_id();
  entry["text_content"] = msg.text_content();
  entry["attached_file_path"] = msg.attached_file_path();
  entry["sent_at"] = msg.sent_at();
  return entry;
}

// ── Публичный API ────────────────────────────────────────────────────────────

std::tuple<int64_t, int64_t, error> MessengerService::SendMessage(
    const nlohmann::json& body) {
  // Валидируем payload
  auto err = this->validateSendPayload(body);
  if (err) {
    return {0, 0, err};
  }

  // Строим protobuf-сообщение
  ChatMessage request;
  err = this->buildProtoMessage(body, request);
  if (err) {
    return {0, 0, err};
  }

  // Синхронный gRPC-вызов
  SendMessageResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->SendMessage(&context, request, &response);
  if (!status.ok()) {
    return {
        0, 0,
        errors::Errorf("gRPC SendMessage failed: {}", status.error_message())};
  }

  return {response.message_id(), response.sent_at(), nullptr};
}

std::tuple<nlohmann::json, error> MessengerService::GetHistory(
    int32_t chatId, int32_t limit, int32_t offset, int64_t afterMessageId) {
  GetChatHistoryRequest request;
  request.set_chat_id(chatId);
  request.set_limit(limit);
  request.set_offset(offset);
  request.set_after_message_id(afterMessageId);

  GetChatHistoryResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->GetChatHistory(&context, request, &response);
  if (!status.ok()) {
    return {nullptr, errors::Errorf("gRPC GetHistory failed: {}",
                                    status.error_message())};
  }

  auto messages = nlohmann::json::array();
  for (const auto& msg : response.messages()) {
    messages.push_back(MessengerService::protoToJson(msg));
  }
  return {messages, nullptr};
}

// ═════════════════════════════════════════════════════════════════════════════
// SendMessageCallState — async обработка SendMessage RPC с записью в БД
// ═════════════════════════════════════════════════════════════════════════════

SendMessageCallState::SendMessageCallState(
    messengerService::AsyncService* asyncService,
    grpc::ServerCompletionQueue* completionQueue,
    std::string dbConnectionString)
    : asyncService(asyncService),
      completionQueue(completionQueue),
      dbConnectionString(std::move(dbConnectionString)),
      responder(&this->context) {
  // Регистрируем себя как обработчик следующего SendMessage-запроса
  this->asyncService->RequestSendMessage(
      &this->context, &this->request, &this->responder, this->completionQueue,
      this->completionQueue, this);
}

bool SendMessageCallState::Proceed(bool ok) {
  if (this->phase == Phase::finish || !ok) {
    // Вызов завершён или отменён — удаляем объект
    delete this;
    return false;
  }

  // Сразу регистрируем новый call state для следующего запроса
  new SendMessageCallState(this->asyncService, this->completionQueue,
                           this->dbConnectionString);

  // Валидируем запрос
  auto err = this->validateRequest();
  if (err) {
    this->response.set_message_id(0);
    this->response.set_sent_at(0);
    this->responder.Finish(
        this->response,
        grpc::Status(grpc::StatusCode::INVALID_ARGUMENT, err->What()), this);
    this->phase = Phase::finish;
    return true;
  }

  // Сохраняем в БД
  int64_t messageId = 0;
  int64_t sentAt = 0;
  err = this->saveToDb(&messageId, &sentAt);
  if (err) {
    this->response.set_message_id(0);
    this->response.set_sent_at(0);
    this->responder.Finish(
        this->response, grpc::Status(grpc::StatusCode::INTERNAL, err->What()),
        this);
    this->phase = Phase::finish;
    return true;
  }

  this->response.set_message_id(messageId);
  this->response.set_sent_at(sentAt);
  this->responder.Finish(this->response, grpc::Status::OK, this);
  this->phase = Phase::finish;
  return true;
}

error SendMessageCallState::validateRequest() const {
  if (this->request.sender_id() <= 0) {
    return ErrorTypes::InvalidSender;
  }
  if (this->request.chat_id() <= 0) {
    return ErrorTypes::InvalidChat;
  }
  if (this->request.text_content().empty() &&
      this->request.attached_file_path().empty()) {
    return ErrorTypes::EmptyMessage;
  }
  return nullptr;
}

error SendMessageCallState::saveToDb(int64_t* outMessageId,
                                     int64_t* outSentAt) const {
  if (outMessageId == nullptr || outSentAt == nullptr) {
    return ErrorTypes::NullPointer;
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    // Вставляем сообщение и получаем его id и время
    const auto query =
        "INSERT INTO Messages (chat_id, sender_id, text_content, "
        "attached_file_path) "
        "VALUES (" +
        transaction.quote(this->request.chat_id()) + ", " +
        transaction.quote(this->request.sender_id()) + ", " +
        transaction.quote(this->request.text_content()) + ", " +
        transaction.quote(this->request.attached_file_path()) +
        ") RETURNING message_id, EXTRACT(EPOCH FROM sent_at)::bigint AS "
        "sent_epoch";

    const auto result = transaction.exec(query);
    transaction.commit();

    if (result.empty()) {
      return errors::New("INSERT returned no rows");
    }

    *outMessageId = result[0]["message_id"].as<int64_t>();
    *outSentAt = result[0]["sent_epoch"].as<int64_t>();
    return nullptr;

  } catch (const std::exception& exception) {
    return errors::Errorf("DB error in saveToDb: {}", exception.what());
  }
}

// ═════════════════════════════════════════════════════════════════════════════
// GetChatHistoryCallState — async обработка GetChatHistory RPC с чтением из БД
// ═════════════════════════════════════════════════════════════════════════════

GetChatHistoryCallState::GetChatHistoryCallState(
    messengerService::AsyncService* asyncService,
    grpc::ServerCompletionQueue* completionQueue,
    std::string dbConnectionString)
    : asyncService(asyncService),
      completionQueue(completionQueue),
      dbConnectionString(std::move(dbConnectionString)),
      responder(&this->context) {
  this->asyncService->RequestGetChatHistory(
      &this->context, &this->request, &this->responder, this->completionQueue,
      this->completionQueue, this);
}

bool GetChatHistoryCallState::Proceed(bool ok) {
  if (this->phase == Phase::finish || !ok) {
    delete this;
    return false;
  }

  // Регистрируем новый call state для следующего запроса
  new GetChatHistoryCallState(this->asyncService, this->completionQueue,
                              this->dbConnectionString);

  if (this->request.chat_id() <= 0) {
    this->responder.Finish(this->response,
                           grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                                        "chat_id must be positive"),
                           this);
    this->phase = Phase::finish;
    return true;
  }

  // Загружаем историю из БД
  std::vector<ChatMessage> messages;
  auto err = this->loadFromDb(&messages);
  if (err) {
    this->responder.Finish(
        this->response, grpc::Status(grpc::StatusCode::INTERNAL, err->What()),
        this);
    this->phase = Phase::finish;
    return true;
  }

  for (const auto& msg : messages) {
    *this->response.add_messages() = msg;
  }

  this->responder.Finish(this->response, grpc::Status::OK, this);
  this->phase = Phase::finish;
  return true;
}

error GetChatHistoryCallState::loadFromDb(
    std::vector<ChatMessage>* messages) const {
  if (messages == nullptr) {
    return ErrorTypes::NullPointer;
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    const auto limit = this->request.limit() > 0 ? this->request.limit() : 50;
    const auto offset = this->request.offset() > 0 ? this->request.offset() : 0;

    // JOIN с Employees для получения full_name и Departments для department
    // Фильтрация по after_message_id для поллинга
    std::string query =
        "SELECT m.message_id, m.sender_id, e.full_name AS sender_name, "
        "       d.name AS department, m.chat_id, m.text_content, "
        "       m.attached_file_path, "
        "       EXTRACT(EPOCH FROM m.sent_at)::bigint AS sent_epoch "
        "FROM Messages m "
        "JOIN Employees e ON m.sender_id = e.employee_id "
        "LEFT JOIN EmployeeDepartments ed ON ed.employee_id = m.sender_id "
        "LEFT JOIN Departments d ON d.department_id = ed.department_id "
        "WHERE m.chat_id = " +
        transaction.quote(this->request.chat_id());

    if (this->request.after_message_id() > 0) {
      query += " AND m.message_id > " +
               transaction.quote(this->request.after_message_id());
    }

    query +=
        " ORDER BY m.message_id ASC"
        " LIMIT " +
        transaction.quote(limit) + " OFFSET " + transaction.quote(offset);

    const auto result = transaction.exec(query);
    transaction.commit();

    messages->clear();
    messages->reserve(result.size());

    for (const auto& row : result) {
      ChatMessage msg;
      msg.set_message_id(row["message_id"].as<int64_t>());
      msg.set_sender_id(row["sender_id"].as<int32_t>());
      msg.set_sender_name(row["sender_name"].c_str());
      msg.set_chat_id(row["chat_id"].as<int32_t>());
      msg.set_text_content(
          row["text_content"].is_null() ? "" : row["text_content"].c_str());
      msg.set_attached_file_path(row["attached_file_path"].is_null()
                                     ? ""
                                     : row["attached_file_path"].c_str());
      msg.set_sent_at(row["sent_epoch"].as<int64_t>());

      if (!row["department"].is_null()) {
        msg.set_department(row["department"].c_str());
      }

      messages->push_back(std::move(msg));
    }

    return nullptr;

  } catch (const std::exception& exception) {
    return errors::Errorf("DB error in loadFromDb: {}", exception.what());
  }
}

// ═════════════════════════════════════════════════════════════════════════════
// AsyncMessengerServer
// ═════════════════════════════════════════════════════════════════════════════

std::tuple<AsyncMessengerServerPtr, error> AsyncMessengerServer::Create(
    const std::string& address, int workerThreadCount,
    const std::string& dbConnectionString) {
  const auto config = Config{
      .address = address,
      .workerThreadCount = workerThreadCount,
      .dbConnectionString = dbConnectionString,
  };
  const auto serverPtr = std::make_shared<AsyncMessengerServer>(config);
  const auto err = serverPtr->start();
  if (err) {
    return {nullptr, err};
  }
  return {serverPtr, nullptr};
}

AsyncMessengerServer::AsyncMessengerServer(const Config& config)
    : config(config) {}

AsyncMessengerServer::~AsyncMessengerServer() { this->Shutdown(); }

error AsyncMessengerServer::start() {
  grpc::ServerBuilder builder;
  builder.AddListeningPort(this->config.address,
                           grpc::InsecureServerCredentials());
  builder.RegisterService(&this->asyncService);
  this->completionQueue = builder.AddCompletionQueue();
  this->server = builder.BuildAndStart();

  if (!this->server) {
    return ErrorTypes::ServerNotBuilt;
  }

  // Регистрируем по одному начальному call state каждого типа
  new SendMessageCallState(&this->asyncService, this->completionQueue.get(),
                           this->config.dbConnectionString);
  new GetChatHistoryCallState(&this->asyncService, this->completionQueue.get(),
                              this->config.dbConnectionString);

  // Запускаем рабочие потоки
  const auto threadCount = std::max(1, this->config.workerThreadCount);
  this->workerThreads.reserve(threadCount);
  for (int i = 0; i < threadCount; ++i) {
    this->workerThreads.emplace_back([this]() { this->workerLoop(); });
  }

  std::println("[INFO] Async messenger gRPC server listening on {}",
               this->config.address);
  return nullptr;
}

void AsyncMessengerServer::workerLoop() {
  void* tag = nullptr;
  bool ok = false;

  while (this->completionQueue->Next(&tag, &ok)) {
    if (tag == nullptr) {
      continue;
    }
    auto* callState = static_cast<ICallState*>(tag);
    callState->Proceed(ok);
  }
}

void AsyncMessengerServer::Wait() {
  if (this->server) {
    this->server->Wait();
  }
}

void AsyncMessengerServer::Shutdown() {
  if (this->stopped.exchange(true)) {
    return;
  }

  if (this->server) {
    this->server->Shutdown();
  }
  if (this->completionQueue) {
    this->completionQueue->Shutdown();
  }

  for (auto& thread : this->workerThreads) {
    if (thread.joinable()) {
      thread.join();
    }
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// RunAsyncMessengerServer — удобная обёртка для main.cpp
// ─────────────────────────────────────────────────────────────────────────────

error RunAsyncMessengerServer(const std::string& address, int workerThreadCount,
                              const std::string& dbConnectionString,
                              const std::atomic<bool>& shutdownFlag) {
  auto [server, createErr] = AsyncMessengerServer::Create(
      address, workerThreadCount, dbConnectionString);

  if (createErr) {
    return errors::Wrap(createErr, "Failed to create AsyncMessengerServer");
  }

  // Ждём сигнала завершения
  while (!shutdownFlag.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }

  server->Shutdown();
  std::println("[INFO] Async messenger server shut down.");
  return nullptr;
}

}  // namespace messenger