#pragma once

#include <grpcpp/grpcpp.h>
#include <grpcpp/server_builder.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <nlohmann/json.hpp>
#include <pqxx/pqxx>
#include <print>
#include <string>
#include <thread>
#include <vector>

#include "errors/errors.hpp"
#include "external_mail_stub.hpp"
#include "kvalog/kvalog.hpp"
#include "mail/mail.grpc.pb.h"
#include "mail/mail.pb.h"
namespace mailSvc {

// Forward declarations
class MailService;
class MailServer;
class MailServiceImpl;

// Type aliases
using MailServicePtr = std::shared_ptr<MailService>;
using MailServerPtr = std::shared_ptr<MailServer>;

/// @brief Ошибки почтового сервиса
namespace ErrorTypes {
inline const auto InvalidSender = errors::New("sender_id must be non-negative");
inline const auto InvalidReceiver =
    errors::New("receiver_email must not be empty");
inline const auto InvalidFolder = errors::New("folder_id must be positive");
inline const auto SystemFolder =
    errors::New("Cannot delete or rename system folder");
inline const auto ServerNotBuilt =
    errors::New("Failed to build gRPC mail server");
inline const auto NullPointer = errors::New("Null pointer argument");
inline const auto EmptyAddress = errors::New("gRPC address must not be empty");
}  // namespace ErrorTypes

// ─────────────────────────────────────────────────────────────────────────────
// MailService — gRPC-клиент (используется RequestRouter / веб-сервером)
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Клиентская обёртка над gRPC-сервисом почты.
/// Предоставляет методы для отправки, получения и управления письмами/папками.
///
class MailService {
 public:
  /// [Fabric Methods]

  /// @brief Создаёт MailService, подключённый к указанному gRPC-адресу
  static std::tuple<MailServicePtr, error> Create(
      const std::string& grpcAddress);

  /// [Mail Operations]

  /// @brief Отправляет письмо. Возвращает (mailId, sentAt, error)
  std::tuple<int64_t, int64_t, error> SendMail(const nlohmann::json& body);

  /// @brief Возвращает список писем пользователя. folderId=0 — все папки
  std::tuple<nlohmann::json, error> GetMails(int32_t userId, int64_t folderId,
                                             int32_t limit, int32_t offset);

  /// @brief Удаляет письмо из базы данных
  error DeleteMail(int64_t mailId);

  /// @brief Перемещает письмо в другую папку
  error MoveMail(int64_t mailId, int64_t folderId);

  /// @brief Помечает письмо как прочитанное
  error MarkRead(int64_t mailId);

  /// [Folder Operations]

  /// @brief Возвращает список папок пользователя (создаёт системные при
  /// необходимости)
  std::tuple<nlohmann::json, error> GetFolders(int32_t userId);

  /// @brief Создаёт новую папку. Возвращает (folderId, error)
  std::tuple<int64_t, error> CreateFolder(int32_t userId,
                                          const std::string& name);

  /// @brief Переименовывает папку
  error RenameFolder(int64_t folderId, const std::string& newName);

  /// @brief Удаляет папку (только не системные)
  error DeleteFolder(int64_t folderId);

  /// [Construction & Destruction]

#pragma region MailService::Construct

  MailService(const MailService&) = delete;
  MailService& operator=(const MailService&) = delete;

  struct Config {
    std::string grpcAddress;
  };

  explicit MailService(const Config& config);
  ~MailService();

#pragma endregion

 private:
#pragma region MailService::PrivateMethods

  /// @brief Валидирует payload отправки письма
  error validateSendPayload(const nlohmann::json& body);

  /// @brief Строит protobuf MailMessage из JSON
  error buildProtoMessage(const nlohmann::json& body,
                          mail::MailMessage& outMsg);

  /// @brief Конвертирует protobuf MailMessage в JSON
  static nlohmann::json protoMailToJson(const mail::MailMessage& msg);

  /// @brief Конвертирует protobuf MailFolder в JSON
  static nlohmann::json protoFolderToJson(const mail::MailFolder& folder);

#pragma endregion

  /// [Properties]

  /// @brief Адрес gRPC-сервера
  std::string grpcAddress;
  /// @brief gRPC-канал
  std::shared_ptr<grpc::Channel> channel;
  /// @brief gRPC-стаб
  std::unique_ptr<mail::mailService::Stub> stub;
};

// ─────────────────────────────────────────────────────────────────────────────
// MailServiceImpl — синхронная реализация gRPC-сервиса
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Синхронная серверная реализация mailService.
/// Каждый RPC-вызов выполняется в потоке из gRPC thread pool.
///
class MailServiceImpl final : public mail::mailService::Service {
 public:
  explicit MailServiceImpl(std::string dbConnectionString);

  grpc::Status SendMail(grpc::ServerContext* context,
                        const mail::SendMailRequest* request,
                        mail::SendMailResponse* response) override;

  grpc::Status GetMails(grpc::ServerContext* context,
                        const mail::GetMailsRequest* request,
                        mail::GetMailsResponse* response) override;

  grpc::Status DeleteMail(grpc::ServerContext* context,
                          const mail::DeleteMailRequest* request,
                          mail::DeleteMailResponse* response) override;

  grpc::Status MoveMail(grpc::ServerContext* context,
                        const mail::MoveMailRequest* request,
                        mail::MoveMailResponse* response) override;

  grpc::Status MarkRead(grpc::ServerContext* context,
                        const mail::MarkReadRequest* request,
                        mail::MarkReadResponse* response) override;

  grpc::Status GetFolders(grpc::ServerContext* context,
                          const mail::GetFoldersRequest* request,
                          mail::GetFoldersResponse* response) override;

  grpc::Status CreateFolder(grpc::ServerContext* context,
                            const mail::CreateFolderRequest* request,
                            mail::CreateFolderResponse* response) override;

  grpc::Status RenameFolder(grpc::ServerContext* context,
                            const mail::RenameFolderRequest* request,
                            mail::RenameFolderResponse* response) override;

  grpc::Status DeleteFolder(grpc::ServerContext* context,
                            const mail::DeleteFolderRequest* request,
                            mail::DeleteFolderResponse* response) override;

 private:
  /// @brief Гарантирует наличие системных папок для пользователя
  error ensureSystemFolders(int32_t userId, pqxx::work& transaction);

  /// @brief Возвращает folder_id системной папки по имени, 0 если не найдена
  int64_t getSystemFolderId(int32_t userId, const std::string& folderName,
                            pqxx::work& transaction);
  /// @brief Строка подключения к PostgreSQL
  std::string dbConnectionString;
};

// ─────────────────────────────────────────────────────────────────────────────
// MailServer — обёртка над gRPC-сервером
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Синхронный gRPC-сервер почтового сервиса.
/// Использует встроенный пул потоков gRPC для обработки запросов.
///
class MailServer {
 public:
  /// [Fabric Methods]

  /// @brief Создаёт и запускает gRPC-сервер почты
  static std::tuple<MailServerPtr, error> Create(
      const std::string& address, const std::string& dbConnectionString);

  /// [Server Control]

  /// @brief Блокирует вызывающий поток до вызова Shutdown()
  void Wait();

  /// @brief Останавливает сервер
  void Shutdown();

  /// [Construction & Destruction]

#pragma region MailServer::Construct

  MailServer(const MailServer&) = delete;
  MailServer& operator=(const MailServer&) = delete;

  struct Config {
    std::string address;
    std::string dbConnectionString;
  };

  explicit MailServer(const Config& config);
  ~MailServer();

#pragma endregion

 private:
  /// @brief Запускает gRPC-сервер
  error start();

  /// [Properties]

  /// @brief Конфигурация сервера
  Config config;
  /// @brief Реализация сервиса
  std::unique_ptr<MailServiceImpl> serviceImpl;
  /// @brief gRPC-сервер
  std::unique_ptr<grpc::Server> server;
  /// @brief Флаг остановки
  std::atomic<bool> stopped = false;
};

///
/// @brief Удобная обёртка: создаёт сервер и блокирует до установки shutdownFlag
///
error RunMailServer(const std::string& address,
                    const std::string& dbConnectionString,
                    const std::atomic<bool>& shutdownFlag);

}  // namespace mailSvc