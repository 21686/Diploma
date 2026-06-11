#pragma once

#include <grpcpp/grpcpp.h>
#include <grpcpp/server_builder.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <pqxx/pqxx>
#include <string>
#include <thread>
#include <vector>

#include "errors/errors.hpp"
#include "file_manager/file_manager.grpc.pb.h"
#include "file_manager/file_manager.pb.h"
#include "kvalog/kvalog.hpp"

namespace fileMgr {

// Forward declarations
class FileManagerService;
class FileManagerServer;
class FileManagerServiceImpl;

// Type aliases
using FileManagerServicePtr = std::shared_ptr<FileManagerService>;
using FileManagerServerPtr = std::shared_ptr<FileManagerServer>;

// ─────────────────────────────────────────────────────────────────────────────
// FileManagerService — gRPC client (used by RequestRouter)
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Client wrapper over the FileManagerService gRPC service.
/// All methods return (result, error) pairs.
///
class FileManagerService {
 public:
  /// [Fabric Methods]

  /// @brief Connects to gRPC server at the given address
  static std::tuple<FileManagerServicePtr, error> Create(
      const std::string& grpcAddress);

  /// [User Operations]

  /// @brief Returns all folders accessible to the given user
  std::tuple<nlohmann::json, error> GetAccessibleFolders(int32_t userId);

  /// @brief Returns subfolders and files inside a folder
  std::tuple<nlohmann::json, error> GetFolderContents(int64_t folderId,
                                                      int32_t userId);

  /// @brief Registers an uploaded file in the database
  std::tuple<int64_t, error> RegisterUpload(int64_t folderId, int32_t userId,
                                            const std::string& fileName,
                                            const std::string& fsPath,
                                            int64_t sizeBytes);

  /// @brief Returns file metadata for download (validates access)
  std::tuple<nlohmann::json, error> GetFileInfo(int64_t fileId, int32_t userId);

  /// @brief Deletes a file from the database and disk
  error DeleteFile(int64_t fileId, int32_t userId);

  /// @brief Appends an action entry to FileServerAuditLog
  error LogAction(int32_t employeeId, const std::string& action, int64_t fileId,
                  int64_t folderId, const std::string& fileName);

  /// [Admin Operations]

  /// @brief Admin login; returns {admin_id, full_name, token}
  std::tuple<nlohmann::json, error> AdminLogin(const std::string& email,
                                               const std::string& passwordHash);

  /// @brief Validates an admin session token
  std::tuple<nlohmann::json, error> ValidateAdminToken(
      const std::string& token);

  /// @brief Returns all folders (for admin tree view)
  std::tuple<nlohmann::json, error> GetAllFolders();

  /// @brief Returns all active employees
  std::tuple<nlohmann::json, error> GetEmployees();

  /// @brief Creates a folder; logs action
  std::tuple<nlohmann::json, error> CreateFolder(
      const std::string& name, int64_t parentId,
      const std::vector<int32_t>& allowedIds, bool isShared, int32_t adminId);

  /// @brief Edits folder name and access; logs action
  std::tuple<nlohmann::json, error> EditFolder(
      int64_t folderId, const std::string& newName,
      const std::vector<int32_t>& allowedIds, bool isShared, int32_t adminId);

  /// @brief Deletes a folder; logs action
  error DeleteFolder(int64_t folderId, int32_t adminId);

  /// [Construction & Destruction]

#pragma region FileManagerService::Construct

  FileManagerService(const FileManagerService&) = delete;
  FileManagerService& operator=(const FileManagerService&) = delete;

  explicit FileManagerService(std::shared_ptr<grpc::Channel> channel);

  ~FileManagerService() = default;

#pragma endregion

 private:
  /// @brief gRPC stub
  std::unique_ptr<fileManager::FileManagerService::Stub> stub;
};

// ─────────────────────────────────────────────────────────────────────────────
// FileManagerServiceImpl — gRPC server implementation
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Synchronous gRPC service implementation.
/// Holds a PostgreSQL connection and manages the filesystem storage.
///
class FileManagerServiceImpl final
    : public fileManager::FileManagerService::Service {
 public:
  explicit FileManagerServiceImpl(const std::string& dbConnectionString,
                                  const std::string& storageRoot);

  ~FileManagerServiceImpl() override = default;

  /// @brief Creates storage directories and ensures "Общее" folder exists
  error Init();

  /// [User RPCs]

  grpc::Status GetAccessibleFolders(grpc::ServerContext* ctx,
                                    const fileManager::GetFoldersRequest* req,
                                    fileManager::FolderList* res) override;

  grpc::Status GetFolderContents(
      grpc::ServerContext* ctx,
      const fileManager::GetFolderContentsRequest* req,
      fileManager::FolderContents* res) override;

  grpc::Status RegisterUpload(
      grpc::ServerContext* ctx, const fileManager::RegisterUploadRequest* req,
      fileManager::RegisterUploadResponse* res) override;

  grpc::Status GetFileInfo(grpc::ServerContext* ctx,
                           const fileManager::GetFileInfoRequest* req,
                           fileManager::FileDownloadInfo* res) override;

  grpc::Status DeleteFile(grpc::ServerContext* ctx,
                          const fileManager::DeleteFileRequest* req,
                          fileManager::StatusResponse* res) override;

  grpc::Status LogAction(grpc::ServerContext* ctx,
                         const fileManager::LogActionRequest* req,
                         fileManager::StatusResponse* res) override;

  /// [Admin RPCs]

  grpc::Status AdminLogin(grpc::ServerContext* ctx,
                          const fileManager::AdminLoginRequest* req,
                          fileManager::AdminLoginResponse* res) override;

  grpc::Status ValidateAdminToken(
      grpc::ServerContext* ctx, const fileManager::ValidateTokenRequest* req,
      fileManager::AdminLoginResponse* res) override;

  grpc::Status GetAllFolders(grpc::ServerContext* ctx,
                             const fileManager::EmptyRequest* req,
                             fileManager::FolderList* res) override;

  grpc::Status CreateFolder(grpc::ServerContext* ctx,
                            const fileManager::CreateFolderRequest* req,
                            fileManager::FolderResponse* res) override;

  grpc::Status EditFolder(grpc::ServerContext* ctx,
                          const fileManager::EditFolderRequest* req,
                          fileManager::FolderResponse* res) override;

  grpc::Status DeleteFolder(grpc::ServerContext* ctx,
                            const fileManager::DeleteFolderRequest* req,
                            fileManager::StatusResponse* res) override;

  grpc::Status GetEmployees(grpc::ServerContext* ctx,
                            const fileManager::EmptyRequest* req,
                            fileManager::EmployeeList* res) override;

 private:
#pragma region FileManagerServiceImpl::PrivateMethods

  /// @brief Returns true if the user can access the folder row
  bool hasAccess(int32_t userId, const pqxx::row& folderRow);

  /// @brief Returns a filename that does not already exist in the directory
  std::string uniqueFileName(const std::filesystem::path& dir,
                             const std::string& name);

  /// @brief Generates a cryptographically random hex token
  std::string generateAdminToken();

  /// @brief Populates a FolderInfo proto from a DB row
  void fillFolderInfo(fileManager::FolderInfo* info, const pqxx::row& row);

#pragma endregion

  /// [Properties]

  /// @brief PostgreSQL connection
  std::unique_ptr<pqxx::connection> dbConnection_;

  /// @brief Mutex to serialize DB access (single connection, multi-threaded
  /// gRPC)
  mutable std::mutex dbMutex_;

  /// @brief Absolute path to the storage root directory
  std::filesystem::path storageRoot_;
};

// ─────────────────────────────────────────────────────────────────────────────
// FileManagerServer — synchronous gRPC server wrapper
// ─────────────────────────────────────────────────────────────────────────────

///
/// @brief
/// Builds and owns the gRPC server for the file manager service.
///
class FileManagerServer {
 public:
  /// [Fabric Methods]

  /// @brief Builds and starts the gRPC server
  static std::tuple<FileManagerServerPtr, error> Create(
      const std::string& address, const std::string& dbConnectionString,
      const std::string& storageRoot);

  /// @brief Blocks until the server shuts down
  void Wait();

  /// @brief Gracefully stops the server
  void Shutdown();

  FileManagerServer(const FileManagerServer&) = delete;
  FileManagerServer& operator=(const FileManagerServer&) = delete;

  ~FileManagerServer() = default;

 private:
  FileManagerServer() = default;

  /// @brief Service implementation
  std::unique_ptr<FileManagerServiceImpl> serviceImpl_;

  /// @brief gRPC server
  std::unique_ptr<grpc::Server> server_;
};

// ── Free function
// ─────────────────────────────────────────────────────────────

/// @brief Starts the file manager server and blocks until shutdownFlag is set
error RunFileManagerServer(const std::string& address,
                           const std::string& dbConnectionString,
                           const std::string& storageRoot,
                           const std::atomic<bool>& shutdownFlag);

}  // namespace fileMgr
