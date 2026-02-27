#include "messenger_service.hpp"

#include <chrono>
#include <print>
#include <thread>

#include "errors/errors.hpp"
#include "kvalog/kvalog.hpp"

namespace policy {

inline constexpr auto maxTextLength = 10'000;
inline constexpr auto maxFilePathLength = 1'024;
inline constexpr auto defaultHistoryLimit = 50;
inline constexpr auto stubMessageId = int64_t{1};
inline constexpr auto stubSentAt = int64_t{0};

}  // namespace policy

namespace messenger {

// ─────────────────────────────────────────────────────────────────────────────
// MessengerService
// ─────────────────────────────────────────────────────────────────────────────

std::tuple<MessengerServicePtr, error> MessengerService::Create(
    const std::string& grpcAddress) {
  const auto config = Config{.grpcAddress = grpcAddress};
  const auto service = std::make_shared<MessengerService>(config);
  return {service, nullptr};
}

MessengerService::MessengerService(const Config& config) {
  this->grpcAddress = config.grpcAddress;
  this->channel = grpc::CreateChannel(config.grpcAddress,
                                      grpc::InsecureChannelCredentials());
  this->stub = messengerService::NewStub(this->channel);
}

MessengerService::~MessengerService() = default;

std::tuple<int64_t, int64_t, error> MessengerService::SendMessage(
    const nlohmann::json& body) {
  // Validate payload
  auto err = this->validateSendPayload(body);
  if (err) {
    return {0, 0, errors::Wrap(err, "Failed to validate send payload")};
  }

  // Build protobuf message
  ChatMessage protoMsg;
  err = this->buildProtoMessage(body, protoMsg);
  if (err) {
    return {0, 0, errors::Wrap(err, "Failed to build proto message")};
  }

  // gRPC call
  SendMessageResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->SendMessage(&context, protoMsg, &response);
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
  request.set_limit(limit > 0 ? limit : policy::defaultHistoryLimit);
  request.set_offset(offset >= 0 ? offset : 0);
  request.set_after_message_id(afterMessageId);

  GetChatHistoryResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->GetChatHistory(&context, request, &response);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::Errorf("gRPC GetChatHistory failed: {}",
                                             status.error_message())};
  }

  auto messages = nlohmann::json::array();
  for (const auto& msg : response.messages()) {
    messages.push_back(MessengerService::protoToJson(msg));
  }

  return {messages, nullptr};
}

error MessengerService::validateSendPayload(const nlohmann::json& body) {
  if (!body.contains("sender_id") || !body["sender_id"].is_number_integer()) {
    return errors::New("Field 'sender_id' is required and must be an integer");
  }

  if (body["sender_id"].get<int32_t>() <= 0) {
    return errors::New("Field 'sender_id' must be positive");
  }

  if (!body.contains("chat_id") || !body["chat_id"].is_number_integer()) {
    return errors::New("Field 'chat_id' is required and must be an integer");
  }

  if (body["chat_id"].get<int32_t>() <= 0) {
    return errors::New("Field 'chat_id' must be positive");
  }

  const bool hasText = body.contains("text_content") &&
                       body["text_content"].is_string() &&
                       !body["text_content"].get<std::string>().empty();

  const bool hasFile = body.contains("attached_file_path") &&
                       body["attached_file_path"].is_string() &&
                       !body["attached_file_path"].get<std::string>().empty();

  if (!hasText && !hasFile) {
    return errors::New(
        "Message must contain text_content or attached_file_path");
  }

  if (hasText &&
      static_cast<int>(body["text_content"].get<std::string>().size()) >
          policy::maxTextLength) {
    return errors::Errorf("text_content exceeds max length of {} characters",
                          policy::maxTextLength);
  }

  if (hasFile &&
      static_cast<int>(body["attached_file_path"].get<std::string>().size()) >
          policy::maxFilePathLength) {
    return errors::Errorf(
        "attached_file_path exceeds max length of {} characters",
        policy::maxFilePathLength);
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
  return {
      {"message_id", msg.message_id()},
      {"sender_id", msg.sender_id()},
      {"sender_name", msg.sender_name()},
      {"department", msg.department()},
      {"text_content", msg.text_content()},
      {"attached_file_path", msg.attached_file_path()},
      {"chat_id", msg.chat_id()},
      {"sent_at", msg.sent_at()},
  };
}

// ─────────────────────────────────────────────────────────────────────────────
// SendMessageCallState
// ─────────────────────────────────────────────────────────────────────────────

SendMessageCallState::SendMessageCallState(
    messengerService::AsyncService* asyncService,
    grpc::ServerCompletionQueue* completionQueue)
    : asyncService(asyncService),
      completionQueue(completionQueue),
      responder(&this->context) {
  // Register: tell gRPC we are ready to receive a SendMessage RPC.
  // When a client calls SendMessage, CQ will return THIS pointer as the tag.
  this->asyncService->RequestSendMessage(
      &this->context, &this->request, &this->responder, this->completionQueue,
      this->completionQueue, this);
}

bool SendMessageCallState::Proceed(bool ok) {
  static auto logger = kvalog::CreateLogger("messenger", "Async::SendMessage");

  if (this->phase == Phase::request) {
    // Immediately spawn a new CallState so the server can accept
    // the next SendMessage RPC while we process this one
    new SendMessageCallState(this->asyncService, this->completionQueue);

    if (!ok) {
      // CQ shutdown or client cancelled — clean up
      return false;
    }

    // Validate and save
    int64_t messageId = 0;
    int64_t sentAt = 0;

    auto err = this->validateRequest();
    if (err) {
      logger.Warning("Validation failed: " + err->What());
      this->responder.FinishWithError(
          grpc::Status(grpc::StatusCode::INVALID_ARGUMENT, err->What()), this);
      this->phase = Phase::finish;
      return true;
    }

    err = this->saveToDb(&messageId, &sentAt);
    if (err) {
      logger.Error("DB save failed: " + err->What());
      this->responder.FinishWithError(
          grpc::Status(grpc::StatusCode::INTERNAL, err->What()), this);
      this->phase = Phase::finish;
      return true;
    }

    // Build response and send asynchronously
    this->response.set_message_id(messageId);
    this->response.set_sent_at(sentAt);

    this->responder.Finish(this->response, grpc::Status::OK, this);
    this->phase = Phase::finish;

    logger.Info("Message saved, id=" + std::to_string(messageId));
    return true;
  }

  // Phase::finish — response was sent, call is complete
  return false;
}

error SendMessageCallState::validateRequest() const {
  if (this->request.sender_id() <= 0) {
    return ErrorTypes::InvalidSender;
  }

  if (this->request.chat_id() <= 0) {
    return ErrorTypes::InvalidChat;
  }

  const auto hasText = !this->request.text_content().empty();
  const auto hasFile = !this->request.attached_file_path().empty();

  if (!hasText && !hasFile) {
    return ErrorTypes::EmptyMessage;
  }

  if (static_cast<int>(this->request.text_content().size()) >
      policy::maxTextLength) {
    return errors::Errorf("text_content exceeds {} characters",
                          policy::maxTextLength);
  }

  if (static_cast<int>(this->request.attached_file_path().size()) >
      policy::maxFilePathLength) {
    return errors::Errorf("attached_file_path exceeds {} characters",
                          policy::maxFilePathLength);
  }

  return nullptr;
}

error SendMessageCallState::saveToDb(int64_t* outMessageId,
                                     int64_t* outSentAt) const {
  if (outMessageId == nullptr || outSentAt == nullptr) {
    return ErrorTypes::NullPointer;
  }

  // TODO: replace with real pqxx INSERT
  // pqxx::connection conn(db::ConnectionString);
  // pqxx::work tx(conn);
  // const auto result = tx.exec_params("INSERT INTO Messages ...", ...);
  // *outMessageId = result[0]["message_id"].as<int64_t>();
  // *outSentAt    = result[0]["sent_at_epoch"].as<int64_t>();
  // tx.commit();

  *outMessageId = policy::stubMessageId;
  *outSentAt = policy::stubSentAt;
  return nullptr;
}

// ─────────────────────────────────────────────────────────────────────────────
// GetChatHistoryCallState
// ─────────────────────────────────────────────────────────────────────────────

GetChatHistoryCallState::GetChatHistoryCallState(
    messengerService::AsyncService* asyncService,
    grpc::ServerCompletionQueue* completionQueue)
    : asyncService(asyncService),
      completionQueue(completionQueue),
      responder(&this->context) {
  this->asyncService->RequestGetChatHistory(
      &this->context, &this->request, &this->responder, this->completionQueue,
      this->completionQueue, this);
}

bool GetChatHistoryCallState::Proceed(bool ok) {
  static auto logger = kvalog::CreateLogger("messenger", "Async::GetHistory");

  if (this->phase == Phase::request) {
    // Spawn next handler immediately
    new GetChatHistoryCallState(this->asyncService, this->completionQueue);

    if (!ok) {
      return false;
    }

    if (this->request.chat_id() <= 0) {
      this->responder.FinishWithError(
          grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                       ErrorTypes::InvalidChat->What()),
          this);
      this->phase = Phase::finish;
      return true;
    }

    std::vector<ChatMessage> messages;

    const auto err = this->loadFromDb(&messages);
    if (err) {
      logger.Error("DB load failed: " + err->What());
      this->responder.FinishWithError(
          grpc::Status(grpc::StatusCode::INTERNAL, err->What()), this);
      this->phase = Phase::finish;
      return true;
    }

    for (const auto& msg : messages) {
      *this->response.add_messages() = msg;
    }

    this->responder.Finish(this->response, grpc::Status::OK, this);
    this->phase = Phase::finish;

    logger.Info("Returned " + std::to_string(messages.size()) + " messages");
    return true;
  }

  return false;
}

error GetChatHistoryCallState::loadFromDb(
    std::vector<ChatMessage>* messages) const {
  if (messages == nullptr) {
    return ErrorTypes::NullPointer;
  }

  // TODO: replace with real pqxx SELECT + JOIN
  // pqxx::connection conn(db::ConnectionString);
  // pqxx::work tx(conn);
  // const auto result = tx.exec_params("SELECT ... FROM Messages WHERE ...",
  // ...); for (const auto& row : result) { ... } tx.commit();

  messages->clear();
  return nullptr;
}

// ─────────────────────────────────────────────────────────────────────────────
// AsyncMessengerServer
// ─────────────────────────────────────────────────────────────────────────────

AsyncMessengerServer::AsyncMessengerServer(const Config& config)
    : config(config) {}

AsyncMessengerServer::~AsyncMessengerServer() { this->Shutdown(); }

std::tuple<AsyncMessengerServerPtr, error> AsyncMessengerServer::Create(
    const std::string& address, int workerThreadCount) {
  const auto serverConfig = Config{
      .address = address,
      .workerThreadCount = workerThreadCount,
  };

  const auto server = std::make_shared<AsyncMessengerServer>(serverConfig);

  // Start the server
  const auto err = server->start();
  if (err) {
    return {nullptr,
            errors::Wrap(err, "Failed to create AsyncMessengerServer")};
  }

  return {server, nullptr};
}

error AsyncMessengerServer::start() {
  static auto logger = kvalog::CreateLogger("messenger", "Server");

  // Build gRPC server
  grpc::ServerBuilder builder;
  builder.AddListeningPort(this->config.address,
                           grpc::InsecureServerCredentials());
  builder.RegisterService(&this->asyncService);

  // CompletionQueue — the heart of async gRPC
  // All RPC events (new request, response sent, cancelled) arrive here
  this->completionQueue = builder.AddCompletionQueue();
  this->server = builder.BuildAndStart();

  if (!this->server) {
    return ErrorTypes::ServerNotBuilt;
  }

  logger.Info("Async gRPC server listening on " + this->config.address);

  // Seed the CQ with one CallState per RPC type.
  // Each CallState will spawn the next one when it picks up a request,
  // so the server can always accept new incoming calls.
  new SendMessageCallState(&this->asyncService, this->completionQueue.get());
  new GetChatHistoryCallState(&this->asyncService, this->completionQueue.get());

  // Start worker threads — they pull events from the single CQ
  this->workerThreads.reserve(this->config.workerThreadCount);

  for (int i = 0; i < this->config.workerThreadCount; ++i) {
    this->workerThreads.emplace_back([this]() { this->workerLoop(); });
  }

  return nullptr;
}

void AsyncMessengerServer::workerLoop() {
  static auto logger = kvalog::CreateLogger("messenger", "WorkerThread");

  void* tag = nullptr;
  bool ok = false;

  // Pull events from the CompletionQueue indefinitely.
  // Next() blocks until an event is available — no busy-waiting, no CPU waste.
  while (this->completionQueue->Next(&tag, &ok)) {
    auto* callState = static_cast<ICallState*>(tag);

    // Proceed() returns false when the call is fully done
    const auto callFinished = !callState->Proceed(ok);
    if (callFinished) {
      delete callState;
    }
  }

  logger.Info("Worker thread exiting.");
}

void AsyncMessengerServer::Wait() {
  if (this->server) {
    this->server->Wait();
  }
}

void AsyncMessengerServer::Shutdown() {
  if (this->stopped.exchange(true)) {
    return;  // Already shut down
  }

  if (this->server) {
    // Deadline: give in-flight calls 2 seconds to finish
    const auto deadline =
        std::chrono::system_clock::now() + std::chrono::seconds(2);
    this->server->Shutdown(deadline);
  }

  // Drain the CQ — unblocks worker threads stuck in Next()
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
// RunAsyncMessengerServer — удобная обёртка для запуска в std::thread
// ─────────────────────────────────────────────────────────────────────────────

error RunAsyncMessengerServer(const std::string& address, int workerThreadCount,
                              const std::atomic<bool>& shutdownFlag) {
  static auto logger = kvalog::CreateLogger("messenger", "Runner");

  // Create and start the server
  auto [server, err] = AsyncMessengerServer::Create(address, workerThreadCount);
  if (err) {
    return errors::Wrap(err, "Failed to start async messenger server");
  }

  logger.Info("Messenger server started. Waiting for shutdown signal...");

  // Watch the shared shutdown flag from the control thread
  while (!shutdownFlag.load(std::memory_order_relaxed)) {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }

  logger.Info("Shutdown flag set. Stopping messenger server...");
  server->Shutdown();

  return nullptr;
}

}  // namespace messenger