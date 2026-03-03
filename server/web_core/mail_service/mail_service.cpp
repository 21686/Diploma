#include "mail_service.hpp"

namespace mailSvc {

// ═════════════════════════════════════════════════════════════════════════════
// MailService — gRPC-клиент
// ═════════════════════════════════════════════════════════════════════════════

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

// ── Приватные хелперы ────────────────────────────────────────────────────────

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
  entry["attached_file"] = msg.attached_file();
  entry["folder_id"] = msg.folder_id();
  entry["sent_at"] = msg.sent_at();
  entry["is_read"] = msg.is_read();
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

// ── Публичный API ────────────────────────────────────────────────────────────

std::tuple<int64_t, int64_t, error> MailService::SendMail(
    const nlohmann::json& body) {
  // Валидируем входные данные
  auto err = this->validateSendPayload(body);
  if (err) {
    return {0, 0, err};
  }

  // Строим protobuf-сообщение
  mail::MailMessage protoMsg;
  err = this->buildProtoMessage(body, protoMsg);
  if (err) {
    return {0, 0, err};
  }

  // Выполняем gRPC-вызов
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

// ═════════════════════════════════════════════════════════════════════════════
// MailServiceImpl — серверная реализация
// ═════════════════════════════════════════════════════════════════════════════

MailServiceImpl::MailServiceImpl(std::string dbConnectionString)
    : dbConnectionString(std::move(dbConnectionString)) {}

// ── Вспомогательный метод ────────────────────────────────────────────────────

namespace {

// Названия системных папок
constexpr auto systemFolderInbox = "Все письма";
constexpr auto systemFolderSpam = "Спам";

}  // namespace

error MailServiceImpl::ensureSystemFolders(int32_t userId,
                                           pqxx::work& transaction) {
  // Проверяем наличие системных папок
  const auto checkQuery = "SELECT COUNT(*) FROM MailFolders WHERE user_id = " +
                          transaction.quote(userId) + " AND is_system = TRUE";

  const auto result = transaction.exec(checkQuery);
  const auto count = result[0][0].as<int64_t>();

  if (count >= 2) {
    return nullptr;
  }

  // Создаём папку "Все письма" если отсутствует
  transaction.exec(
      "INSERT INTO MailFolders (user_id, name, is_system) "
      "SELECT " +
      transaction.quote(userId) + ", " + transaction.quote(systemFolderInbox) +
      ", TRUE "
      "WHERE NOT EXISTS ("
      "  SELECT 1 FROM MailFolders "
      "  WHERE user_id = " +
      transaction.quote(userId) +
      "  AND name = " + transaction.quote(systemFolderInbox) + ")");

  // Создаём папку "Спам" если отсутствует
  transaction.exec(
      "INSERT INTO MailFolders (user_id, name, is_system) "
      "SELECT " +
      transaction.quote(userId) + ", " + transaction.quote(systemFolderSpam) +
      ", TRUE "
      "WHERE NOT EXISTS ("
      "  SELECT 1 FROM MailFolders "
      "  WHERE user_id = " +
      transaction.quote(userId) +
      "  AND name = " + transaction.quote(systemFolderSpam) + ")");

  return nullptr;
}

// ── SendMail ─────────────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::SendMail(grpc::ServerContext* /*context*/,
                                       const mail::SendMailRequest* request,
                                       mail::SendMailResponse* response) {
  static auto logger = kvalog::CreateLogger("mail", "SendMail");

  const auto& msg = request->mail();

  if (msg.receiver_email().empty()) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "receiver_email must not be empty");
  }

  // Определяем: внутренний или внешний получатель
  const auto isExternalReceiver = (msg.receiver_id() == 0);

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    // Если получатель внутренний — убеждаемся, что у него есть системные папки
    int64_t targetFolderId = 0;
    if (!isExternalReceiver) {
      const auto err =
          this->ensureSystemFolders(msg.receiver_id(), transaction);
      if (err) {
        return grpc::Status(grpc::StatusCode::INTERNAL, err->What());
      }

      // Получаем folder_id папки "Все письма" получателя
      const auto folderResult = transaction.exec(
          "SELECT folder_id FROM MailFolders "
          "WHERE user_id = " +
          transaction.quote(msg.receiver_id()) + " AND name = " +
          transaction.quote(std::string(systemFolderInbox)) + " LIMIT 1");

      if (!folderResult.empty()) {
        targetFolderId = folderResult[0]["folder_id"].as<int64_t>();
      }
    }

    const auto sentAt = std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::system_clock::now().time_since_epoch())
                            .count();

    // Вставляем письмо в базу данных
    const auto insertResult = transaction.exec(
        "INSERT INTO Mails "
        "(sender_id, sender_email, sender_name, receiver_id, receiver_email, "
        " subject, body, attached_file, folder_id, sent_at, is_read) "
        "VALUES (" +
        transaction.quote(msg.sender_id()) + ", " +
        transaction.quote(msg.sender_email()) + ", " +
        transaction.quote(msg.sender_name()) + ", " +
        transaction.quote(msg.receiver_id()) + ", " +
        transaction.quote(msg.receiver_email()) + ", " +
        transaction.quote(msg.subject()) + ", " +
        transaction.quote(msg.body()) + ", " +
        transaction.quote(msg.attached_file()) + ", " +
        (targetFolderId > 0 ? transaction.quote(targetFolderId) : "NULL") +
        ", " + transaction.quote(sentAt) +
        ", FALSE) "
        "RETURNING mail_id");

    const auto mailId = insertResult[0]["mail_id"].as<int64_t>();
    transaction.commit();

    response->set_mail_id(mailId);
    response->set_sent_at(sentAt);

    logger.Info("Mail sent: id=" + std::to_string(mailId) +
                " to=" + msg.receiver_email());

    // Если получатель внешний — запускаем stub отправки
    if (isExternalReceiver) {
      const auto sendErr = externalMail::ExternalMailSender::Send(
          msg.receiver_email(), msg.sender_name(), msg.subject(), msg.body());
      if (sendErr) {
        logger.Warning("External mail send failed (stub): " + sendErr->What());
      }
    }

    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger.Error(std::string("SendMail DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── GetMails ─────────────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::GetMails(grpc::ServerContext* /*context*/,
                                       const mail::GetMailsRequest* request,
                                       mail::GetMailsResponse* response) {
  static auto logger = kvalog::CreateLogger("mail", "GetMails");

  if (request->user_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "user_id must be positive");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    // Убеждаемся, что системные папки существуют
    const auto err = this->ensureSystemFolders(request->user_id(), transaction);
    if (err) {
      return grpc::Status(grpc::StatusCode::INTERNAL, err->What());
    }

    const auto limit = request->limit() > 0 ? request->limit() : int32_t{50};
    const auto offset = request->offset() > 0 ? request->offset() : int32_t{0};

    // Строим запрос с фильтрацией по папке или по получателю
    std::string query =
        "SELECT m.mail_id, m.sender_id, m.sender_email, m.sender_name, "
        "       m.receiver_id, m.receiver_email, m.subject, m.body, "
        "       m.attached_file, m.folder_id, m.sent_at, m.is_read "
        "FROM Mails m ";

    if (request->folder_id() > 0) {
      query += "WHERE m.folder_id = " + transaction.quote(request->folder_id());
    } else {
      // Все письма пользователя — через его папки
      query +=
          "JOIN MailFolders f ON m.folder_id = f.folder_id "
          "WHERE f.user_id = " +
          transaction.quote(request->user_id());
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
    logger.Error(std::string("GetMails DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── DeleteMail
// ────────────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::DeleteMail(grpc::ServerContext* /*context*/,
                                         const mail::DeleteMailRequest* request,
                                         mail::DeleteMailResponse* response) {
  static auto logger = kvalog::CreateLogger("mail", "DeleteMail");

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
    logger.Info("Mail deleted: id=" + std::to_string(request->mail_id()));
    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger.Error(std::string("DeleteMail DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── MoveMail ─────────────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::MoveMail(grpc::ServerContext* /*context*/,
                                       const mail::MoveMailRequest* request,
                                       mail::MoveMailResponse* response) {
  static auto logger = kvalog::CreateLogger("mail", "MoveMail");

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
    logger.Info("Mail " + std::to_string(request->mail_id()) +
                " moved to folder " + std::to_string(request->folder_id()));
    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger.Error(std::string("MoveMail DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── MarkRead ─────────────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::MarkRead(grpc::ServerContext* /*context*/,
                                       const mail::MarkReadRequest* request,
                                       mail::MarkReadResponse* response) {
  static auto logger = kvalog::CreateLogger("mail", "MarkRead");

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
    logger.Error(std::string("MarkRead DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── GetFolders
// ────────────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::GetFolders(grpc::ServerContext* /*context*/,
                                         const mail::GetFoldersRequest* request,
                                         mail::GetFoldersResponse* response) {
  static auto logger = kvalog::CreateLogger("mail", "GetFolders");

  if (request->user_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "user_id must be positive");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    // Создаём системные папки если их нет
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
    logger.Error(std::string("GetFolders DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── CreateFolder
// ──────────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::CreateFolder(
    grpc::ServerContext* /*context*/, const mail::CreateFolderRequest* request,
    mail::CreateFolderResponse* response) {
  static auto logger = kvalog::CreateLogger("mail", "CreateFolder");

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
        transaction.quote(request->name()) +
        ", FALSE) "
        "RETURNING folder_id");
    transaction.commit();

    const auto folderId = result[0]["folder_id"].as<int64_t>();
    response->set_folder_id(folderId);

    logger.Info("Folder created: id=" + std::to_string(folderId) +
                " name=" + request->name());
    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger.Error(std::string("CreateFolder DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── RenameFolder
// ──────────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::RenameFolder(
    grpc::ServerContext* /*context*/, const mail::RenameFolderRequest* request,
    mail::RenameFolderResponse* response) {
  static auto logger = kvalog::CreateLogger("mail", "RenameFolder");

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

    // Проверяем, что папка не системная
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
    logger.Error(std::string("RenameFolder DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ── DeleteFolder
// ──────────────────────────────────────────────────────────────

grpc::Status MailServiceImpl::DeleteFolder(
    grpc::ServerContext* /*context*/, const mail::DeleteFolderRequest* request,
    mail::DeleteFolderResponse* response) {
  static auto logger = kvalog::CreateLogger("mail", "DeleteFolder");

  if (request->folder_id() <= 0) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "folder_id must be positive");
  }

  try {
    pqxx::connection connection(this->dbConnectionString);
    pqxx::work transaction{connection};

    // Проверяем системную папку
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

    // Письма из удаляемой папки перемещаем в "Все письма" того же пользователя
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
    logger.Info("Folder deleted: id=" + std::to_string(request->folder_id()));
    return grpc::Status::OK;

  } catch (const std::exception& exception) {
    logger.Error(std::string("DeleteFolder DB error: ") + exception.what());
    return grpc::Status(grpc::StatusCode::INTERNAL, exception.what());
  }
}

// ═════════════════════════════════════════════════════════════════════════════
// MailServer
// ═════════════════════════════════════════════════════════════════════════════

std::tuple<MailServerPtr, error> MailServer::Create(
    const std::string& address, const std::string& dbConnectionString) {
  const auto config = Config{
      .address = address,
      .dbConnectionString = dbConnectionString,
  };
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

// ─────────────────────────────────────────────────────────────────────────────
// RunMailServer — удобная обёртка для main.cpp
// ─────────────────────────────────────────────────────────────────────────────

error RunMailServer(const std::string& address,
                    const std::string& dbConnectionString,
                    const std::atomic<bool>& shutdownFlag) {
  auto [server, createErr] = MailServer::Create(address, dbConnectionString);
  if (createErr) {
    return errors::Wrap(createErr, "Failed to create MailServer");
  }

  // Ждём сигнала завершения
  while (!shutdownFlag.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }

  server->Shutdown();
  std::println("[INFO] Mail gRPC server shut down.");
  return nullptr;
}

}  // namespace mailSvc