#include "messanger_service.hpp"

#include <errors/errors.hpp>
#include <grpcpp/server_builder.h>
#include <grpcpp/server.h>
#include <kvalog/kvalog.hpp>
#include <nlohmann/json.hpp>
#include <pqxx/pqxx>

#include <cstdint>
#include <ctime>
#include <print>
#include <string>
#include <vector>

// ── Constants ──────────────────────────────────────────────────────────────────

namespace policy
{
inline constexpr int    MaxTextLength       = 10000;
inline constexpr int    MaxFilePathLength   = 1024;   // matches VARCHAR(1024) in schema
inline constexpr int    DefaultHistoryLimit = 50;
}  // namespace policy

namespace db
{
inline constexpr auto ConnectionString =
    "host=localhost port=5432 dbname=corporate_system user=postgres password=admin";
}  // namespace db

// ═══════════════════════════════════════════════════════════════════════════════
// messenger::MessengerService  — HTTP-side gRPC bridge
// ═══════════════════════════════════════════════════════════════════════════════

namespace messenger
{

std::tuple<MessengerServicePtr, error> MessengerService::Create(const std::string & grpcAddress)
{
    const auto config  = Config{.grpcAddress = grpcAddress};
    const auto service = std::make_shared<MessengerService>(config);
    return {service, nullptr};
}

MessengerService::MessengerService(const Config & config)
{
    this->grpcAddress = config.grpcAddress;
    this->channel = grpc::CreateChannel(config.grpcAddress, grpc::InsecureChannelCredentials());
    this->stub    = messanger::MessangerService::NewStub(this->channel);
}

MessengerService::~MessengerService() = default;

// ── SendMessage ────────────────────────────────────────────────────────────────

std::tuple<int64_t, int64_t, error> MessengerService::SendMessage(const nlohmann::json & body)
{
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
        return {0, 0, errors::Errorf("gRPC SendMessage failed: {}", status.error_message())};
    }

    return {response.message_id(), response.sent_at(), nullptr};
}

// ── GetHistory ─────────────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> MessengerService::GetHistory(int32_t chatId,
                                                                int32_t limit,
                                                                int32_t offset,
                                                                int64_t afterMessageId)
{
    GetChatHistoryRequest request;
    request.set_chat_id(chatId);
    request.set_limit(limit > 0 ? limit : policy::DefaultHistoryLimit);
    request.set_offset(offset >= 0 ? offset : 0);
    request.set_after_message_id(afterMessageId);

    GetChatHistoryResponse response;
    grpc::ClientContext context;

    const auto status = this->stub->GetChatHistory(&context, request, &response);
    if (!status.ok()) {
        return {{}, errors::Errorf("gRPC GetChatHistory failed: {}", status.error_message())};
    }

    auto messages = nlohmann::json::array();
    for (const auto & msg : response.messages()) {
        messages.push_back(MessengerService::protoToJson(msg));
    }

    return {messages, nullptr};
}

// ── Private helpers ────────────────────────────────────────────────────────────

error MessengerService::validateSendPayload(const nlohmann::json & body)
{
    // sender_id — обязательный FK на Employees
    if (!body.contains("sender_id") || !body["sender_id"].is_number_integer()) {
        return errors::New("Field 'sender_id' is required and must be an integer");
    }

    if (body["sender_id"].get<int32_t>() <= 0) {
        return errors::New("Field 'sender_id' must be positive");
    }

    // chat_id — обязательный FK на Chats
    if (!body.contains("chat_id") || !body["chat_id"].is_number_integer()) {
        return errors::New("Field 'chat_id' is required and must be an integer");
    }

    if (body["chat_id"].get<int32_t>() <= 0) {
        return errors::New("Field 'chat_id' must be positive");
    }

    // Должен быть хотя бы текст или файл
    const bool hasText = body.contains("text_content")
                         && body["text_content"].is_string()
                         && !body["text_content"].get<std::string>().empty();

    const bool hasFile = body.contains("attached_file_path")
                         && body["attached_file_path"].is_string()
                         && !body["attached_file_path"].get<std::string>().empty();

    if (!hasText && !hasFile) {
        return errors::New("Message must contain text_content or attached_file_path");
    }

    if (hasText
        && static_cast<int>(body["text_content"].get<std::string>().size()) > policy::MaxTextLength)
    {
        return errors::Errorf("text_content exceeds max length of {} characters",
                              policy::MaxTextLength);
    }

    if (hasFile
        && static_cast<int>(body["attached_file_path"].get<std::string>().size())
               > policy::MaxFilePathLength)
    {
        return errors::Errorf("attached_file_path exceeds max length of {} characters",
                              policy::MaxFilePathLength);
    }

    return nullptr;
}

error MessengerService::buildProtoMessage(const nlohmann::json & body, ChatMessage & outMsg)
{
    outMsg.set_sender_id(body["sender_id"].get<int32_t>());
    outMsg.set_chat_id(body["chat_id"].get<int32_t>());

    if (body.contains("text_content") && body["text_content"].is_string()) {
        outMsg.set_text_content(body["text_content"].get<std::string>());
    }

    if (body.contains("attached_file_path") && body["attached_file_path"].is_string()) {
        outMsg.set_attached_file_path(body["attached_file_path"].get<std::string>());
    }

    return nullptr;
}

nlohmann::json MessengerService::protoToJson(const ChatMessage & msg)
{
    return {
        {"message_id",          msg.message_id()},
        {"sender_id",           msg.sender_id()},
        {"sender_name",         msg.sender_name()},
        {"department",          msg.department()},
        {"text_content",        msg.text_content()},
        {"attached_file_path",  msg.attached_file_path()},
        {"chat_id",             msg.chat_id()},
        {"sent_at",             msg.sent_at()},
    };
}

}  // namespace messenger


// ═══════════════════════════════════════════════════════════════════════════════
// MessangerServiceImpl — gRPC server, работает с реальной схемой PostgreSQL
// ═══════════════════════════════════════════════════════════════════════════════

grpc::Status MessangerServiceImpl::SendMessage(grpc::ServerContext * /*context*/,
                                               const ChatMessage * request,
                                               SendMessageResponse * response)
{
    static auto logger = kvalog::CreateLogger("messenger", "gRPC::SendMessage");

    if (request == nullptr || response == nullptr) {
        return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT, "Null request or response");
    }

    // Validate fields
    auto err = this->validateMessage(request);
    if (err) {
        logger.Warning("Validation failed: " + err->What());
        return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT, err->What());
    }

    // Persist to DB
    int64_t messageId = 0;
    int64_t sentAt    = 0;
    err = this->saveMessageToDb(request, &messageId, &sentAt);
    if (err) {
        logger.Error("DB save failed: " + err->What());
        return grpc::Status(grpc::StatusCode::INTERNAL, err->What());
    }

    response->set_message_id(messageId);
    response->set_sent_at(sentAt);

    logger.Info("Saved message_id=" + std::to_string(messageId));
    return grpc::Status::OK;
}

grpc::Status MessangerServiceImpl::GetChatHistory(grpc::ServerContext * /*context*/,
                                                   const GetChatHistoryRequest * request,
                                                   GetChatHistoryResponse * response)
{
    static auto logger = kvalog::CreateLogger("messenger", "gRPC::GetHistory");

    if (request == nullptr || response == nullptr) {
        return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT, "Null request or response");
    }

    if (request->chat_id() <= 0) {
        return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT, "chat_id must be positive");
    }

    const int32_t limit          = request->limit() > 0  ? request->limit()  : policy::DefaultHistoryLimit;
    const int32_t offset         = request->offset() >= 0 ? request->offset() : 0;
    const int64_t afterMessageId = request->after_message_id();

    std::vector<ChatMessage> messages;
    auto err = this->loadHistoryFromDb(request->chat_id(), limit, offset, afterMessageId, &messages);
    if (err) {
        logger.Error("DB load failed: " + err->What());
        return grpc::Status(grpc::StatusCode::INTERNAL, err->What());
    }

    for (const auto & msg : messages) {
        *response->add_messages() = msg;
    }

    return grpc::Status::OK;
}

// ── validateMessage ────────────────────────────────────────────────────────────

error MessangerServiceImpl::validateMessage(const ChatMessage * msg) const
{
    // sender_id — FK на Employees, должен быть положительным
    if (msg->sender_id() <= 0) {
        return errors::New("sender_id must be positive");
    }

    // chat_id — FK на Chats
    if (msg->chat_id() <= 0) {
        return errors::New("chat_id must be positive");
    }

    // Нужно хотя бы одно из двух
    const bool hasText = !msg->text_content().empty();
    const bool hasFile = !msg->attached_file_path().empty();

    if (!hasText && !hasFile) {
        return errors::New("Message must have text_content or attached_file_path");
    }

    if (static_cast<int>(msg->text_content().size()) > policy::MaxTextLength) {
        return errors::Errorf("text_content too long (max {} chars)", policy::MaxTextLength);
    }

    // VARCHAR(1024) constraint
    if (static_cast<int>(msg->attached_file_path().size()) > policy::MaxFilePathLength) {
        return errors::Errorf("attached_file_path too long (max {} chars)",
                              policy::MaxFilePathLength);
    }

    return nullptr;
}

// ── saveMessageToDb ────────────────────────────────────────────────────────────

error MessangerServiceImpl::saveMessageToDb(const ChatMessage * msg,
                                             int64_t * outMessageId,
                                             int64_t * outSentAt) const
{
    static auto logger = kvalog::CreateLogger("messenger", "DB::Save");

    if (outMessageId == nullptr || outSentAt == nullptr) {
        return errors::New("Output pointer is null");
    }

    try {
        pqxx::connection connection(db::ConnectionString);
        pqxx::work transaction(connection);

        // Проверяем, что sender_id существует в Employees и статус 'работает'
        const auto employeeCheck = transaction.exec_params(
            "SELECT employee_id FROM Employees WHERE employee_id = $1 AND status = 'работает'",
            msg->sender_id()
        );

        if (employeeCheck.empty()) {
            return errors::Errorf("Sender with employee_id={} not found or not active",
                                  msg->sender_id());
        }

        // Проверяем, что chat_id существует в Chats
        const auto chatCheck = transaction.exec_params(
            "SELECT chat_id FROM Chats WHERE chat_id = $1",
            msg->chat_id()
        );

        if (chatCheck.empty()) {
            return errors::Errorf("Chat with chat_id={} not found", msg->chat_id());
        }

        // INSERT — attached_file_path может быть NULL
        const auto result = transaction.exec_params(
            "INSERT INTO Messages (chat_id, sender_id, text_content, attached_file_path) "
            "VALUES ($1, $2, $3, $4) "
            "RETURNING message_id, EXTRACT(EPOCH FROM sent_at)::BIGINT",
            msg->chat_id(),
            msg->sender_id(),
            msg->text_content().empty()       ? pqxx::zview{} : pqxx::zview{msg->text_content()},
            msg->attached_file_path().empty() ? pqxx::zview{} : pqxx::zview{msg->attached_file_path()}
        );

        if (result.empty()) {
            return errors::New("INSERT returned no rows");
        }

        *outMessageId = result[0]["message_id"].as<int64_t>();
        *outSentAt    = result[0]["extract"].as<int64_t>();

        transaction.commit();

        logger.Info("Saved message_id=" + std::to_string(*outMessageId));
        return nullptr;

    } catch (const std::exception & exception) {
        logger.Error("saveMessageToDb exception: " + std::string(exception.what()));
        return errors::Wrap(errors::New(exception.what()), "Failed to save message");
    }
}

// ── loadHistoryFromDb ──────────────────────────────────────────────────────────

error MessangerServiceImpl::loadHistoryFromDb(int32_t chatId,
                                               int32_t limit,
                                               int32_t offset,
                                               int64_t afterMessageId,
                                               std::vector<ChatMessage> * messages) const
{
    static auto logger = kvalog::CreateLogger("messenger", "DB::Load");

    if (messages == nullptr) {
        return errors::New("Output messages vector is null");
    }

    try {
        pqxx::connection connection(db::ConnectionString);
        pqxx::work transaction(connection);

        // JOIN Messages → Employees → EmployeeDepartments → Departments
        // Получаем имя отправителя и название отдела без дополнительных запросов
        const auto result = transaction.exec_params(
            "SELECT "
            "  m.message_id, "
            "  m.sender_id, "
            "  e.full_name        AS sender_name, "
            "  COALESCE(d.name, '') AS department, "
            "  m.text_content, "
            "  COALESCE(m.attached_file_path, '') AS attached_file_path, "
            "  m.chat_id, "
            "  EXTRACT(EPOCH FROM m.sent_at)::BIGINT AS sent_at "
            "FROM Messages m "
            "  JOIN Employees e ON e.employee_id = m.sender_id "
            "  LEFT JOIN EmployeeDepartments ed ON ed.employee_id = m.sender_id "
            "  LEFT JOIN Departments d ON d.department_id = ed.department_id "
            "WHERE m.chat_id = $1 "
            "  AND m.message_id > $2 "
            "ORDER BY m.message_id ASC "
            "LIMIT $3 OFFSET $4",
            chatId,
            afterMessageId,
            limit,
            offset
        );

        messages->clear();
        messages->reserve(result.size());

        for (const auto & row : result) {
            ChatMessage msg;
            msg.set_message_id(row["message_id"].as<int64_t>());
            msg.set_sender_id(row["sender_id"].as<int32_t>());
            msg.set_sender_name(row["sender_name"].c_str());
            msg.set_department(row["department"].c_str());
            msg.set_chat_id(chatId);
            msg.set_sent_at(row["sent_at"].as<int64_t>());

            if (!row["text_content"].is_null()) {
                msg.set_text_content(row["text_content"].c_str());
            }

            if (!row["attached_file_path"].is_null()) {
                msg.set_attached_file_path(row["attached_file_path"].c_str());
            }

            messages->push_back(std::move(msg));
        }

        transaction.commit();
        return nullptr;

    } catch (const std::exception & exception) {
        logger.Error("loadHistoryFromDb exception: " + std::string(exception.what()));
        return errors::Wrap(errors::New(exception.what()), "Failed to load chat history");
    }
}

// ── RunMessengerServer ─────────────────────────────────────────────────────────

error RunMessengerServer(const std::string & serverAddress)
{
    if (serverAddress.empty()) {
        return errors::New("Server address is empty");
    }

    MessangerServiceImpl service;
    grpc::ServerBuilder builder;
    builder.AddListeningPort(serverAddress, grpc::InsecureServerCredentials());
    builder.RegisterService(&service);

    const auto server = builder.BuildAndStart();
    if (!server) {
        return errors::Errorf("Failed to start gRPC messenger server on {}", serverAddress);
    }

    std::println("Messenger gRPC server listening on {}", serverAddress);
    server->Wait();
    return nullptr;
}
