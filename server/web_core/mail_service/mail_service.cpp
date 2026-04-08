#include "mail_service.hpp"

namespace mailSvc {

// ═══════════════════════════════════════════════════════════════════════
// MailService — gRPC-клиент
// ═══════════════════════════════════════════════════════════════════════

std::tuple<MailServicePtr, error> MailService::Create(
    const std::string& grpcAddress) {
  if (grpcAddress.empty()) {
    return {nullptr, ErrorTypes::EmptyAddress};
  }
  const auto config = Config{.grpcAddress = grpcAddress};
  const auto service = std::make_shared<MailService>(config);
  return {service, nullptr};
}

MailService::MailService(const Config& config)
    : grpcAddress(config.grpcAddress) {
  this->channel = grpc::CreateChannel(this->grpcAddress,
                                      grpc::InsecureChannelCredentials());
  this->stub = mail::mailService::NewStub(this->channel);
}

MailService::~MailService() = default;

// ── Приватные хелперы ────────────────────────────────────────────────

error MailService::validateSendPayload(const nlohmann::json& body) {
  if (!body.contains("sender_id") || !body["sender_id"].is_number_integer()) {
    return ErrorTypes::InvalidSender;
  }
  if (!body.contains("receiver_email") || !body["receiver_email"].is_string() ||
      body["receiver_email"].get<std::string>().empty()) {
    return ErrorTypes::InvalidReceiver;
  }
  return nullptr;
}

error MailService::buildProtoMessage(const nlohmann::json& body,
                                     mail::MailMessage& outMsg) {
  outMsg.set_sender_id(body["sender_id"].get<int32_t>());
  outMsg.set_receiver_email(body["receiver_email"].get<std::string>());

  if (body.contains("sender_email") && body["sender_email"].is_string()) {
    outMsg.set_sender_email(body["sender_email"].get<std::string>());
  }
  if (body.contains("sender_name") && body["sender_name"].is_string()) {
    outMsg.set_sender_name(body["sender_name"].get<std::string>());
  }
  if (body.contains("receiver_id") && body["receiver_id"].is_number_integer()) {
    outMsg.set_receiver_id(body["receiver_id"].get<int32_t>());
  }
  if (body.contains("subject") && body["subject"].is_string()) {
    outMsg.set_subject(body["subject"].get<std::string>());
  }
  if (body.contains("body") && body["body"].is_string()) {
    outMsg.set_body(body["body"].get<std::string>());
  }
  // attached_file содержит JSON-массив имён файлов, сериализованный в строку.
  // Нормализация (array → string) выполнена в request_router до вызова gRPC.
  if (body.contains("attached_file") && body["attached_file"].is_string()) {
    outMsg.set_attached_file(body["attached_file"].get<std::string>());
  }
  return nullptr;
}

nlohmann::json MailService::protoMailToJson(const mail::MailMessage& msg) {
  nlohmann::json entry;
  entry["mail_id"] = msg.mail_id();
  entry["sender_id"] = msg.sender_id();
  entry["sender_email"] = msg.sender_email();
  entry["sender_name"] = msg.sender_name();
  entry["receiver_id"] = msg.receiver_id();
  entry["receiver_email"] = msg.receiver_email();
  entry["subject"] = msg.subject();
  entry["body"] = msg.body();
  entry["folder_id"] = msg.folder_id();
  entry["sent_at"] = msg.sent_at();
  entry["is_read"] = msg.is_read();

  // Десериализуем attached_file: если это JSON-массив — раскрываем,
  // если одиночная строка — оборачиваем. Клиент всегда получает массив.
  const auto& rawFile = msg.attached_file();
  if (!rawFile.empty() && rawFile.front() == '[') {
    try {
      entry["attached_files"] = nlohmann::json::parse(rawFile);
    } catch (...) {
      entry["attached_files"] = nlohmann::json::array({rawFile});
    }
  } else if (!rawFile.empty()) {
    entry["attached_files"] = nlohmann::json::array({rawFile});
  } else {
    entry["attached_files"] = nlohmann::json::array();
  }
  // Оставляем старое поле для обратной совместимости
  entry["attached_file"] = rawFile;

  return entry;
}

nlohmann::json MailService::protoFolderToJson(const mail::MailFolder& folder) {
  nlohmann::json entry;
  entry["folder_id"] = folder.folder_id();
  entry["user_id"] = folder.user_id();
  entry["name"] = folder.name();
  entry["is_system"] = folder.is_system();
  return entry;
}

// ── Публичный API ────────────────────────────────────────────────────

std::tuple<int64_t, int64_t, error> MailService::SendMail(
    const nlohmann::json& body) {
  auto err = this->validateSendPayload(body);
  if (err) {
    return {0, 0, err};
  }

  mail::MailMessage protoMsg;
  err = this->buildProtoMessage(body, protoMsg);
  if (err) {
    return {0, 0, err};
  }

  mail::SendMailRequest request;
  *request.mutable_mail() = protoMsg;

  mail::SendMailResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->SendMail(&context, request, &response);
  if (!status.ok()) {
    return {0, 0,
            errors::Errorf("gRPC SendMail failed: {}", status.error_message())};
  }

  return {response.mail_id(), response.sent_at(), nullptr};
}

std::tuple<nlohmann::json, error> MailService::GetMails(int32_t userId,
                                                        int64_t folderId,
                                                        int32_t limit,
                                                        int32_t offset) {
  mail::GetMailsRequest request;
  request.set_user_id(userId);
  request.set_folder_id(folderId);
  request.set_limit(limit);
  request.set_offset(offset);

  mail::GetMailsResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->GetMails(&context, request, &response);
  if (!status.ok()) {
    return {nullptr,
            errors::Errorf("gRPC GetMails failed: {}", status.error_message())};
  }

  auto mails = nlohmann::json::array();
  for (const auto& msg : response.mails()) {
    mails.push_back(MailService::protoMailToJson(msg));
  }
  return {mails, nullptr};
}

error MailService::DeleteMail(int64_t mailId) {
  mail::DeleteMailRequest request;
  request.set_mail_id(mailId);

  mail::DeleteMailResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->DeleteMail(&context, request, &response);
  if (!status.ok()) {
    return errors::Errorf("gRPC DeleteMail failed: {}", status.error_message());
  }
  return nullptr;
}

error MailService::MoveMail(int64_t mailId, int64_t folderId) {
  mail::MoveMailRequest request;
  request.set_mail_id(mailId);
  request.set_folder_id(folderId);

  mail::MoveMailResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->MoveMail(&context, request, &response);
  if (!status.ok()) {
    return errors::Errorf("gRPC MoveMail failed: {}", status.error_message());
  }
  return nullptr;
}

error MailService::MarkRead(int64_t mailId) {
  mail::MarkReadRequest request;
  request.set_mail_id(mailId);

  mail::MarkReadResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->MarkRead(&context, request, &response);
  if (!status.ok()) {
    return errors::Errorf("gRPC MarkRead failed: {}", status.error_message());
  }
  return nullptr;
}

std::tuple<nlohmann::json, error> MailService::GetFolders(int32_t userId) {
  mail::GetFoldersRequest request;
  request.set_user_id(userId);

  mail::GetFoldersResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->GetFolders(&context, request, &response);
  if (!status.ok()) {
    return {nullptr, errors::Errorf("gRPC GetFolders failed: {}",
                                    status.error_message())};
  }

  auto folders = nlohmann::json::array();
  for (const auto& folder : response.folders()) {
    folders.push_back(MailService::protoFolderToJson(folder));
  }
  return {folders, nullptr};
}

std::tuple<int64_t, error> MailService::CreateFolder(int32_t userId,
                                                     const std::string& name) {
  mail::CreateFolderRequest request;
  request.set_user_id(userId);
  request.set_name(name);

  mail::CreateFolderResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->CreateFolder(&context, request, &response);
  if (!status.ok()) {
    return {0, errors::Errorf("gRPC CreateFolder failed: {}",
                              status.error_message())};
  }
  return {response.folder_id(), nullptr};
}

error MailService::RenameFolder(int64_t folderId, const std::string& newName) {
  mail::RenameFolderRequest request;
  request.set_folder_id(folderId);
  request.set_new_name(newName);

  mail::RenameFolderResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->RenameFolder(&context, request, &response);
  if (!status.ok()) {
    return errors::Errorf("gRPC RenameFolder failed: {}",
                          status.error_message());
  }
  return nullptr;
}

error MailService::DeleteFolder(int64_t folderId) {
  mail::DeleteFolderRequest request;
  request.set_folder_id(folderId);

  mail::DeleteFolderResponse response;
  grpc::ClientContext context;

  const auto status = this->stub->DeleteFolder(&context, request, &response);
  if (!status.ok()) {
    return errors::Errorf("gRPC DeleteFolder failed: {}",
                          status.error_message());
  }
  return nullptr;
}

// ═══════════════════════════════════════════════════════════════════════
// MailServiceImpl — серверная реализация
// ═══════════════════════════════════════════════════════════════════════

MailServiceImpl::MailServiceImpl(std::string dbConnectionString)
    : dbConnectionString(std::move(dbConnectionString)) {}

// ── Константы системных папок ────────────────────────────────────────

namespace {

constexpr auto systemFolderInbox = "Все письма";
constexpr auto systemFolderSpam = "Спам";
constexpr auto systemFolderSent = "Отправленные";  // ← новая папка

// Теперь три системные папки
constexpr int32_t expectedSystemFolderCount = 3;

}  // namespace

// ── ensureSystemFolders ──────────────────────────────────────────────

error MailServiceImpl::ensureSystemFolders(int32_t userId,
                                           pqxx::work& transaction) {
  const auto checkQuery = "SELECT COUNT(*) FROM MailFolders WHERE user_id = " +
                          transaction.quote(userId) + " AND is_system = TRUE";

  const auto result = transaction.exec(checkQuery);
  const auto count = result[0][0].as<int64_t>();

  if (count >= expectedSystemFolderCount) {
    return nullptr;
  }

  // Создаём "Все письма" если отсутствует
  transaction.exec(
      "INSERT INTO MailFolders (user_id, name, is_system) "
      "SELECT " +
      transaction.quote(userId) + ", " + transaction.quote(systemFolderInbox) +
      ", TRUE "
      "WHERE NOT EXISTS ("
      "  SELECT 1 FROM MailFolders WHERE user_id = " +
      transaction.quote(userId) +
      "  AND name = " + transaction.quote(systemFolderInbox) + ")");

  // Создаём "Спам" если отсутствует
  transaction.exec(
      "INSERT INTO MailFolders (user_id, name, is_system) "
      "SELECT " +
      transaction.quote(userId) + ", " + transaction.quote(systemFolderSpam) +
      ", TRUE "
      "WHERE NOT EXISTS ("
      "  SELECT 1 FROM MailFolders WHERE user_id = " +
      transaction.quote(userId) +
      "  AND name = " + transaction.quote(systemFolderSpam) + ")");

  // Создаём "Отправленные" если отсутствует
  transaction.exec(
      "INSERT INTO MailFolders (user_id, name, is_system) "
      "SELECT " +
      transaction.quote(userId) + ", " + transaction.quote(systemFolderSent) +
      ", TRUE "
      "WHERE NOT EXISTS ("
      "  SELECT 1 FROM MailFolders WHERE user_id = " +
      transaction.quote(userId) +
      "  AND name = " + transaction.quote(systemFolderSent) + ")");

  return nullptr;
}

// ── getSystemFolderId ────────────────────────────────────────────────

int64_t MailServiceImpl::getSystemFolderId(int32_t userId,
                                           const std::string& folderName,
                                           pqxx::work& transaction) {
  const auto result = transaction.exec(
      "SELECT folder_id FROM MailFolders "
      "WHERE user_id = " +
      transaction.quote(userId) + " AND name = " +
      transaction.quote(folderName) + " AND is_system = TRUE LIMIT 1");

  if (result.empty()) {
    return 0;
  }
  return result[0]["folder_id"].as<int64_t>();
}

// ── SendMail ─────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::SendMail(grpc::ServerContext* /*context*/,
                                       const mail::SendMailRequest* request,
                                       mail::SendMailResponse* response) {
  kvalog::Logger::Context context;
  context.appName = "mail";
  context.moduleName = "SendMail";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  const auto& msg = request->mail();

  if (msg.receiver_email().empty()) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "receiver_email must not be empty");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    // ── Ключевая проверка: ищем получателя в БД по email (case-insensitive).
    // Если найден — это локальный сотрудник, доставка идёт внутри сервера.
    // Если не найден — внешний получатель, используем ExternalMailSender stub.
    const auto receiverLookup = transaction.exec(
        "SELECT employee_id FROM employees "
        "WHERE LOWER(email) = LOWER(" +
        transaction.quote(msg.receiver_email()) + ") LIMIT 1");

    const auto isLocalReceiver = !receiverLookup.empty();
    const auto actualReceiverId =
        isLocalReceiver ? receiverLookup[0]["employee_id"].as<int32_t>()
                        : int32_t{0};

    if (isLocalReceiver) {
      logger->Info("Local receiver resolved: email=" + msg.receiver_email() +
                  " id=" + std::to_string(actualReceiverId));
    }

    // Обеспечиваем системные папки отправителя (включая "Отправленные")
    const auto senderFoldersErr =
        this->ensureSystemFolders(msg.sender_id(), transaction);
    if (senderFoldersErr) {
      return grpc::Status(grpc::StatusCode::INTERNAL, senderFoldersErr->What());
    }

    // Если локальный получатель — обеспечиваем его системные папки
    int64_t receiverInboxId = 0;
    if (isLocalReceiver) {
      const auto receiverFoldersErr =
          this->ensureSystemFolders(actualReceiverId, transaction);
      if (receiverFoldersErr) {
        return grpc::Status(grpc::StatusCode::INTERNAL,
                            receiverFoldersErr->What());
      }

      receiverInboxId = this->getSystemFolderId(actualReceiverId,
                                                systemFolderInbox, transaction);
    }

    const auto sentAt = std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::system_clock::now().time_since_epoch())
                            .count();

    // Вставляем письмо в папку получателя (входящие)
    const auto receiverInsert = transaction.exec(
        "INSERT INTO Mails "
        "(sender_id, sender_email, sender_name, receiver_id, receiver_email, "
        " subject, body, attached_file, folder_id, sent_at, is_read) "
        "VALUES (" +
        transaction.quote(msg.sender_id()) + ", " +
        transaction.quote(msg.sender_email()) + ", " +
        transaction.quote(msg.sender_name()) + ", " +
        transaction.quote(actualReceiverId) + ", " +
        transaction.quote(msg.receiver_email()) + ", " +
        transaction.quote(msg.subject()) + ", " +
        transaction.quote(msg.body()) + ", " +
        transaction.quote(msg.attached_file()) + ", " +
        (receiverInboxId > 0 ? transaction.quote(receiverInboxId) : "NULL") +
        ", " + transaction.quote(sentAt) +
        ", FALSE) "
        "RETURNING mail_id");

    const auto mailId = receiverInsert[0]["mail_id"].as<int64_t>();

    if (isLocalReceiver) {
      logger->Info("Mail delivered locally: id=" + std::to_string(mailId) +
                  " to user_id=" + std::to_string(actualReceiverId));
    } else {
      logger->Info("Mail queued for external delivery: id=" +
                  std::to_string(mailId) + " to=" + msg.receiver_email());
    }

    // Вставляем копию в папку "Отправленные" отправителя (is_read = TRUE)
    const auto sentFolderId =
        this->getSystemFolderId(msg.sender_id(), systemFolderSent, transaction);

    if (sentFolderId > 0) {
      transaction.exec(
          "INSERT INTO Mails "
          "(sender_id, sender_email, sender_name, receiver_id, receiver_email, "
          " subject, body, attached_file, folder_id, sent_at, is_read) "
          "VALUES (" +
          transaction.quote(msg.sender_id()) + ", " +
          transaction.quote(msg.sender_email()) + ", " +
          transaction.quote(msg.sender_name()) + ", " +
          transaction.quote(actualReceiverId) + ", " +
          transaction.quote(msg.receiver_email()) + ", " +
          transaction.quote(msg.subject()) + ", " +
          transaction.quote(msg.body()) + ", " +
          transaction.quote(msg.attached_file()) + ", " +
          transaction.quote(sentFolderId) + ", " + transaction.quote(sentAt) +
          ", TRUE)");  // is_read = TRUE — отправленное уже прочитано
    }

    transaction.commit();

    response->set_mail_id(mailId);
    response->set_sent_at(sentAt);

    // Если внешний получатель — используем заглушку SMTP
    if (!isLocalReceiver) {
      const auto sendErr = externalMail::ExternalMailSender::Send(
          msg.receiver_email(), msg.sender_name(), msg.subject(), msg.body());
      if (sendErr) {
        logger->Warning("External mail send failed (stub): " + sendErr->What());
      }
    }

    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger->Error(std::string("SendMail DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── GetMails ─────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::GetMails(grpc::ServerContext* /*context*/,
                                       const mail::GetMailsRequest* request,
                                       mail::GetMailsResponse* response) {
  kvalog::Logger::Context context;
  context.appName = "mail";
  context.moduleName = "GetMails";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (request->user_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "user_id must be positive");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    const auto err = this->ensureSystemFolders(request->user_id(), transaction);
    if (err) {
      return grpc::Status(grpc::StatusCode::INTERNAL, err->What());
    }

    const auto limit = request->limit() > 0 ? request->limit() : int32_t{50};
    const auto offset = request->offset() > 0 ? request->offset() : int32_t{0};

    std::string query =
        "SELECT m.mail_id, m.sender_id, m.sender_email, m.sender_name, "
        "       m.receiver_id, m.receiver_email, m.subject, m.body, "
        "       m.attached_file, m.folder_id, m.sent_at, m.is_read "
        "FROM Mails m ";

    if (request->folder_id() > 0) {
      query += "WHERE m.folder_id = " + transaction.quote(request->folder_id());
    } else {
      // Возвращаем все письма пользователя:
      // 1) письма в любой из его папок
      // 2) письма, адресованные ему, но не привязанные к папке (folder_id IS NULL)
      query +=
          "WHERE (m.folder_id IN ("
          "  SELECT folder_id FROM MailFolders WHERE user_id = " +
          transaction.quote(request->user_id()) +
          ") OR (m.receiver_id = " +
          transaction.quote(request->user_id()) +
          " AND m.folder_id IS NULL))";
    }

    query +=
        " ORDER BY m.sent_at DESC"
        " LIMIT " +
        transaction.quote(limit) + " OFFSET " + transaction.quote(offset);

    const auto result = transaction.exec(query);
    transaction.commit();

    for (const auto& row : result) {
      auto* msg = response->add_mails();
      msg->set_mail_id(row["mail_id"].as<int64_t>());
      msg->set_sender_id(row["sender_id"].as<int32_t>());
      msg->set_sender_email(row["sender_email"].c_str());
      msg->set_sender_name(row["sender_name"].c_str());
      msg->set_receiver_id(row["receiver_id"].as<int32_t>());
      msg->set_receiver_email(row["receiver_email"].c_str());
      msg->set_subject(row["subject"].is_null() ? "" : row["subject"].c_str());
      msg->set_body(row["body"].is_null() ? "" : row["body"].c_str());
      msg->set_attached_file(
          row["attached_file"].is_null() ? "" : row["attached_file"].c_str());
      msg->set_folder_id(
          row["folder_id"].is_null() ? 0 : row["folder_id"].as<int64_t>());
      msg->set_sent_at(row["sent_at"].as<int64_t>());
      msg->set_is_read(row["is_read"].as<bool>());
    }

    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger->Error(std::string("GetMails DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── DeleteMail ───────────────────────────────────────────────────────

grpc::Status MailServiceImpl::DeleteMail(grpc::ServerContext* /*context*/,
                                         const mail::DeleteMailRequest* request,
                                         mail::DeleteMailResponse* response) {
  kvalog::Logger::Context context;
  context.appName = "mail";
  context.moduleName = "DeleteMail";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (request->mail_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "mail_id must be positive");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    transaction.exec("DELETE FROM Mails WHERE mail_id = " +
                     transaction.quote(request->mail_id()));
    transaction.commit();

    response->set_success(true);
    logger->Info("Mail deleted: id=" + std::to_string(request->mail_id()));
    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger->Error(std::string("DeleteMail DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── MoveMail ─────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::MoveMail(grpc::ServerContext* /*context*/,
                                       const mail::MoveMailRequest* request,
                                       mail::MoveMailResponse* response) {
  kvalog::Logger::Context context;
  context.appName = "mail";
  context.moduleName = "MoveMail";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (request->mail_id() <= 0 || request->folder_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "mail_id and folder_id must be positive");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    transaction.exec(
        "UPDATE Mails SET folder_id = " +
        transaction.quote(request->folder_id()) +
        " WHERE mail_id = " + transaction.quote(request->mail_id()));
    transaction.commit();

    response->set_success(true);
    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger->Error(std::string("MoveMail DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── MarkRead ─────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::MarkRead(grpc::ServerContext* /*context*/,
                                       const mail::MarkReadRequest* request,
                                       mail::MarkReadResponse* response) {
  kvalog::Logger::Context context;
  context.appName = "mail";
  context.moduleName = "MarkRead";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (request->mail_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "mail_id must be positive");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    transaction.exec("UPDATE Mails SET is_read = TRUE WHERE mail_id = " +
                     transaction.quote(request->mail_id()));
    transaction.commit();

    response->set_success(true);
    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger->Error(std::string("MarkRead DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── GetFolders ───────────────────────────────────────────────────────

grpc::Status MailServiceImpl::GetFolders(grpc::ServerContext* /*context*/,
                                         const mail::GetFoldersRequest* request,
                                         mail::GetFoldersResponse* response) {
  kvalog::Logger::Context context;
  context.appName = "mail";
  context.moduleName = "GetFolders";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (request->user_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "user_id must be positive");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    // Создаём все три системные папки если нужно
    const auto err = this->ensureSystemFolders(request->user_id(), transaction);
    if (err) {
      return grpc::Status(grpc::StatusCode::INTERNAL, err->What());
    }

    const auto result = transaction.exec(
        "SELECT folder_id, user_id, name, is_system "
        "FROM MailFolders "
        "WHERE user_id = " +
        transaction.quote(request->user_id()) +
        " ORDER BY is_system DESC, folder_id ASC");
    transaction.commit();

    for (const auto& row : result) {
      auto* folder = response->add_folders();
      folder->set_folder_id(row["folder_id"].as<int64_t>());
      folder->set_user_id(row["user_id"].as<int32_t>());
      folder->set_name(row["name"].c_str());
      folder->set_is_system(row["is_system"].as<bool>());
    }

    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger->Error(std::string("GetFolders DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── CreateFolder ─────────────────────────────────────────────────────

grpc::Status MailServiceImpl::CreateFolder(
    grpc::ServerContext* /*context*/, const mail::CreateFolderRequest* request,
    mail::CreateFolderResponse* response) {
  kvalog::Logger::Context context;
  context.appName = "mail";
  context.moduleName = "CreateFolder";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (request->user_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "user_id must be positive");
  }
  if (request->name().empty()) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "Folder name must not be empty");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    const auto result = transaction.exec(
        "INSERT INTO MailFolders (user_id, name, is_system) VALUES (" +
        transaction.quote(request->user_id()) + ", " +
        transaction.quote(request->name()) + ", FALSE) RETURNING folder_id");
    transaction.commit();

    const auto folderId = result[0]["folder_id"].as<int64_t>();
    response->set_folder_id(folderId);

    logger->Info("Folder created: id=" + std::to_string(folderId));
    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger->Error(std::string("CreateFolder DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── RenameFolder ─────────────────────────────────────────────────────

grpc::Status MailServiceImpl::RenameFolder(
    grpc::ServerContext* /*context*/, const mail::RenameFolderRequest* request,
    mail::RenameFolderResponse* response) {
  kvalog::Logger::Context context;
  context.appName = "mail";
  context.moduleName = "RenameFolder";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (request->folder_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "folder_id must be positive");
  }
  if (request->new_name().empty()) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "New name must not be empty");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    const auto check = transaction.exec(
        "SELECT is_system FROM MailFolders WHERE folder_id = " +
        transaction.quote(request->folder_id()));

    if (check.empty()) {
      return grpc::Status(grpc::StatusCode::NOT_FOUND, "Folder not found");
    }
    if (check[0]["is_system"].as<bool>()) {
      return grpc::Status(grpc::StatusCode::PERMISSION_DENIED,
                          ErrorTypes::SystemFolder->What());
    }

    transaction.exec(
        "UPDATE MailFolders SET name = " +
        transaction.quote(request->new_name()) +
        " WHERE folder_id = " + transaction.quote(request->folder_id()));
    transaction.commit();

    response->set_success(true);
    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger->Error(std::string("RenameFolder DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── DeleteFolder ─────────────────────────────────────────────────────

grpc::Status MailServiceImpl::DeleteFolder(
    grpc::ServerContext* /*context*/, const mail::DeleteFolderRequest* request,
    mail::DeleteFolderResponse* response) {
  kvalog::Logger::Context context;
  context.appName = "mail";
  context.moduleName = "DeleteFolder";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (request->folder_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "folder_id must be positive");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    const auto check = transaction.exec(
        "SELECT is_system FROM MailFolders WHERE folder_id = " +
        transaction.quote(request->folder_id()));

    if (check.empty()) {
      return grpc::Status(grpc::StatusCode::NOT_FOUND, "Folder not found");
    }
    if (check[0]["is_system"].as<bool>()) {
      return grpc::Status(grpc::StatusCode::PERMISSION_DENIED,
                          ErrorTypes::SystemFolder->What());
    }

    transaction.exec(
        "UPDATE Mails SET folder_id = ("
        "  SELECT f2.folder_id FROM MailFolders f2 "
        "  JOIN MailFolders f1 ON f1.user_id = f2.user_id "
        "  WHERE f1.folder_id = " +
        transaction.quote(request->folder_id()) +
        "  AND f2.name = 'Все письма' AND f2.is_system = TRUE LIMIT 1"
        ") WHERE folder_id = " +
        transaction.quote(request->folder_id()));

    transaction.exec("DELETE FROM MailFolders WHERE folder_id = " +
                     transaction.quote(request->folder_id()));
    transaction.commit();

    response->set_success(true);
    logger->Info("Folder deleted: id=" + std::to_string(request->folder_id()));
    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger->Error(std::string("DeleteFolder DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ═══════════════════════════════════════════════════════════════════════
// MailServer
// ═══════════════════════════════════════════════════════════════════════

std::tuple<MailServerPtr, error> MailServer::Create(
    const std::string& address, const std::string& dbConnectionString) {
  const auto config =
      Config{.address = address, .dbConnectionString = dbConnectionString};
  const auto serverPtr = std::make_shared<MailServer>(config);
  const auto err = serverPtr->start();
  if (err) {
    return {nullptr, err};
  }
  return {serverPtr, nullptr};
}

MailServer::MailServer(const Config& config) : config(config) {}
MailServer::~MailServer() { this->Shutdown(); }

error MailServer::start() {
  this->serviceImpl =
      std::make_unique<MailServiceImpl>(this->config.dbConnectionString);

  grpc::ServerBuilder builder;
  builder.AddListeningPort(this->config.address,
                           grpc::InsecureServerCredentials());
  builder.RegisterService(this->serviceImpl.get());

  this->server = builder.BuildAndStart();
  if (!this->server) {
    return ErrorTypes::ServerNotBuilt;
  }

  std::println("[INFO] Mail gRPC server listening on {}", this->config.address);
  return nullptr;
}

void MailServer::Wait() {
  if (this->server) {
    this->server->Wait();
  }
}

void MailServer::Shutdown() {
  if (this->stopped.exchange(true)) {
    return;
  }
  if (this->server) {
    this->server->Shutdown();
  }
}

error RunMailServer(const std::string& address,
                    const std::string& dbConnectionString,
                    const std::atomic<bool>& shutdownFlag) {
  auto [server, createErr] = MailServer::Create(address, dbConnectionString);
  if (createErr) {
    return errors::Wrap(createErr, "Failed to create MailServer");
  }

  while (!shutdownFlag.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }

  server->Shutdown();
  std::println("[INFO] Mail gRPC server shut down.");
  return nullptr;
}

}  // namespace mailSvc