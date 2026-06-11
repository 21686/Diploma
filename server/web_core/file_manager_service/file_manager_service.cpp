#include "file_manager_service.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

#include "password_hasher.hpp"

namespace fileMgr {

// ── Helper: convert proto FolderInfo to JSON
// ──────────────────────────────────

static nlohmann::json folderToJson(const fileManager::FolderInfo& f) {
  nlohmann::json j;
  j["folder_id"] = f.folder_id();
  j["name"] = f.name();
  j["parent_id"] = f.parent_id();
  j["fs_path"] = f.fs_path();
  j["is_shared"] = f.is_shared();
  j["allowed_employee_ids"] = nlohmann::json::array();
  for (const auto id : f.allowed_employee_ids()) {
    j["allowed_employee_ids"].push_back(id);
  }
  return j;
}

// ── Helper: convert proto FileInfo to JSON
// ────────────────────────────────────

static nlohmann::json fileInfoToJson(const fileManager::FileInfo& f) {
  nlohmann::json j;
  j["file_id"] = f.file_id();
  j["folder_id"] = f.folder_id();
  j["name"] = f.name();
  j["fs_path"] = f.fs_path();
  j["size_bytes"] = f.size_bytes();
  j["uploaded_by"] = f.uploaded_by();
  j["uploaded_at"] = f.uploaded_at();
  return j;
}

// =============================================================================
// FileManagerService — gRPC client
// =============================================================================

FileManagerService::FileManagerService(std::shared_ptr<grpc::Channel> channel)
    : stub(fileManager::FileManagerService::NewStub(channel)) {}

std::tuple<FileManagerServicePtr, error> FileManagerService::Create(
    const std::string& grpcAddress) {
  if (grpcAddress.empty()) {
    return {nullptr, errors::New("gRPC address must not be empty")};
  }
  auto channel =
      grpc::CreateChannel(grpcAddress, grpc::InsecureChannelCredentials());
  return {std::make_shared<FileManagerService>(channel), nullptr};
}

// ── User operations
// ───────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> FileManagerService::GetAccessibleFolders(
    int32_t userId) {
  fileManager::GetFoldersRequest req;
  req.set_user_id(userId);
  fileManager::FolderList res;
  grpc::ClientContext ctx;
  const auto st = this->stub->GetAccessibleFolders(&ctx, req, &res);
  if (!st.ok()) {
    return {nlohmann::json{},
            errors::New("gRPC GetAccessibleFolders: " + st.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }
  nlohmann::json arr = nlohmann::json::array();
  for (const auto& f : res.folders()) {
    arr.push_back(folderToJson(f));
  }
  return {arr, nullptr};
}

std::tuple<nlohmann::json, error> FileManagerService::GetFolderContents(
    int64_t folderId, int32_t userId) {
  fileManager::GetFolderContentsRequest req;
  req.set_folder_id(folderId);
  req.set_user_id(userId);
  fileManager::FolderContents res;
  grpc::ClientContext ctx;
  const auto st = this->stub->GetFolderContents(&ctx, req, &res);
  if (!st.ok()) {
    return {nlohmann::json{},
            errors::New("gRPC GetFolderContents: " + st.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }
  nlohmann::json j;
  j["subfolders"] = nlohmann::json::array();
  j["files"] = nlohmann::json::array();
  for (const auto& f : res.subfolders()) {
    j["subfolders"].push_back(folderToJson(f));
  }
  for (const auto& f : res.files()) {
    j["files"].push_back(fileInfoToJson(f));
  }
  return {j, nullptr};
}

std::tuple<int64_t, error> FileManagerService::RegisterUpload(
    int64_t folderId, int32_t userId, const std::string& fileName,
    const std::string& fsPath, int64_t sizeBytes) {
  fileManager::RegisterUploadRequest req;
  req.set_folder_id(folderId);
  req.set_user_id(userId);
  req.set_file_name(fileName);
  req.set_fs_path(fsPath);
  req.set_size_bytes(sizeBytes);
  fileManager::RegisterUploadResponse res;
  grpc::ClientContext ctx;
  const auto st = this->stub->RegisterUpload(&ctx, req, &res);
  if (!st.ok()) {
    return {0, errors::New("gRPC RegisterUpload: " + st.error_message())};
  }
  if (!res.error().empty()) {
    return {0, errors::New(res.error())};
  }
  return {res.file_id(), nullptr};
}

std::tuple<nlohmann::json, error> FileManagerService::GetFileInfo(
    int64_t fileId, int32_t userId) {
  fileManager::GetFileInfoRequest req;
  req.set_file_id(fileId);
  req.set_user_id(userId);
  fileManager::FileDownloadInfo res;
  grpc::ClientContext ctx;
  const auto st = this->stub->GetFileInfo(&ctx, req, &res);
  if (!st.ok()) {
    return {nlohmann::json{},
            errors::New("gRPC GetFileInfo: " + st.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }
  nlohmann::json j;
  j["fs_path"] = res.fs_path();
  j["file_name"] = res.file_name();
  j["size_bytes"] = res.size_bytes();
  return {j, nullptr};
}

error FileManagerService::DeleteFile(int64_t fileId, int32_t userId) {
  fileManager::DeleteFileRequest req;
  req.set_file_id(fileId);
  req.set_user_id(userId);
  fileManager::StatusResponse res;
  grpc::ClientContext ctx;
  const auto st = this->stub->DeleteFile(&ctx, req, &res);
  if (!st.ok()) {
    return errors::New("gRPC DeleteFile: " + st.error_message());
  }
  if (!res.ok()) {
    return errors::New(res.error());
  }
  return nullptr;
}

error FileManagerService::LogAction(int32_t employeeId,
                                    const std::string& action, int64_t fileId,
                                    int64_t folderId,
                                    const std::string& fileName) {
  fileManager::LogActionRequest req;
  req.set_employee_id(employeeId);
  req.set_action(action);
  req.set_file_id(fileId);
  req.set_folder_id(folderId);
  req.set_file_name(fileName);
  fileManager::StatusResponse res;
  grpc::ClientContext ctx;
  const auto st = this->stub->LogAction(&ctx, req, &res);
  if (!st.ok()) {
    return errors::New("gRPC LogAction: " + st.error_message());
  }
  return nullptr;
}

// ── Admin operations
// ──────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> FileManagerService::AdminLogin(
    const std::string& email, const std::string& passwordHash) {
  fileManager::AdminLoginRequest req;
  req.set_email(email);
  req.set_password_hash(passwordHash);
  fileManager::AdminLoginResponse res;
  grpc::ClientContext ctx;
  const auto st = this->stub->AdminLogin(&ctx, req, &res);
  if (!st.ok()) {
    return {nlohmann::json{},
            errors::New("gRPC AdminLogin: " + st.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }
  nlohmann::json j;
  j["admin_id"] = res.admin_id();
  j["full_name"] = res.full_name();
  j["token"] = res.token();
  return {j, nullptr};
}

std::tuple<nlohmann::json, error> FileManagerService::ValidateAdminToken(
    const std::string& token) {
  fileManager::ValidateTokenRequest req;
  req.set_token(token);
  fileManager::AdminLoginResponse res;
  grpc::ClientContext ctx;
  const auto st = this->stub->ValidateAdminToken(&ctx, req, &res);
  if (!st.ok()) {
    return {nlohmann::json{},
            errors::New("gRPC ValidateAdminToken: " + st.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }
  nlohmann::json j;
  j["admin_id"] = res.admin_id();
  j["full_name"] = res.full_name();
  j["token"] = res.token();
  return {j, nullptr};
}

std::tuple<nlohmann::json, error> FileManagerService::GetAllFolders() {
  fileManager::EmptyRequest req;
  fileManager::FolderList res;
  grpc::ClientContext ctx;
  const auto st = this->stub->GetAllFolders(&ctx, req, &res);
  if (!st.ok()) {
    return {nlohmann::json{},
            errors::New("gRPC GetAllFolders: " + st.error_message())};
  }
  nlohmann::json arr = nlohmann::json::array();
  for (const auto& f : res.folders()) {
    arr.push_back(folderToJson(f));
  }
  return {arr, nullptr};
}

std::tuple<nlohmann::json, error> FileManagerService::GetEmployees() {
  fileManager::EmptyRequest req;
  fileManager::EmployeeList res;
  grpc::ClientContext ctx;
  const auto st = this->stub->GetEmployees(&ctx, req, &res);
  if (!st.ok()) {
    return {nlohmann::json{},
            errors::New("gRPC GetEmployees: " + st.error_message())};
  }
  nlohmann::json arr = nlohmann::json::array();
  for (const auto& e : res.employees()) {
    nlohmann::json ej;
    ej["employee_id"] = e.employee_id();
    ej["full_name"] = e.full_name();
    arr.push_back(ej);
  }
  return {arr, nullptr};
}

std::tuple<nlohmann::json, error> FileManagerService::CreateFolder(
    const std::string& name, int64_t parentId,
    const std::vector<int32_t>& allowedIds, bool isShared, int32_t adminId) {
  fileManager::CreateFolderRequest req;
  req.set_name(name);
  req.set_parent_id(parentId);
  req.set_is_shared(isShared);
  req.set_admin_id(adminId);
  for (const auto id : allowedIds) {
    req.add_allowed_employee_ids(id);
  }
  fileManager::FolderResponse res;
  grpc::ClientContext ctx;
  const auto st = this->stub->CreateFolder(&ctx, req, &res);
  if (!st.ok()) {
    return {nlohmann::json{},
            errors::New("gRPC CreateFolder: " + st.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }
  return {folderToJson(res.folder()), nullptr};
}

std::tuple<nlohmann::json, error> FileManagerService::EditFolder(
    int64_t folderId, const std::string& newName,
    const std::vector<int32_t>& allowedIds, bool isShared, int32_t adminId) {
  fileManager::EditFolderRequest req;
  req.set_folder_id(folderId);
  req.set_new_name(newName);
  req.set_is_shared(isShared);
  req.set_admin_id(adminId);
  for (const auto id : allowedIds) {
    req.add_allowed_employee_ids(id);
  }
  fileManager::FolderResponse res;
  grpc::ClientContext ctx;
  const auto st = this->stub->EditFolder(&ctx, req, &res);
  if (!st.ok()) {
    return {nlohmann::json{},
            errors::New("gRPC EditFolder: " + st.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }
  return {folderToJson(res.folder()), nullptr};
}

error FileManagerService::DeleteFolder(int64_t folderId, int32_t adminId) {
  fileManager::DeleteFolderRequest req;
  req.set_folder_id(folderId);
  req.set_admin_id(adminId);
  fileManager::StatusResponse res;
  grpc::ClientContext ctx;
  const auto st = this->stub->DeleteFolder(&ctx, req, &res);
  if (!st.ok()) {
    return errors::New("gRPC DeleteFolder: " + st.error_message());
  }
  if (!res.ok()) {
    return errors::New(res.error());
  }
  return nullptr;
}

// =============================================================================
// FileManagerServiceImpl — gRPC server
// =============================================================================

FileManagerServiceImpl::FileManagerServiceImpl(
    const std::string& dbConnectionString, const std::string& storageRoot)
    : storageRoot_(storageRoot) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "ServiceImpl";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  try {
    this->dbConnection_ =
        std::make_unique<pqxx::connection>(dbConnectionString);
    logger->Info("DB connected");
  } catch (const std::exception& e) {
    logger->Error(std::string("DB connect failed: ") + e.what());
  }
}

error FileManagerServiceImpl::Init() {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "Init";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  std::error_code ec;
  std::filesystem::create_directories(this->storageRoot_, ec);
  if (ec) {
    return errors::New("Cannot create storage root: " + ec.message());
  }

  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    return errors::New("DB not connected");
  }

  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};
    const auto result = tx.exec(
        "SELECT folder_id FROM FileServerFolders "
        "WHERE name = " +
        tx.quote("\xD0\x9E\xD0\xB1\xD1\x89\xD0\xB5\xD0\xB5") +
        " AND parent_id IS NULL");

    if (result.empty()) {
      const std::string sharedPath =
          "\xD0\x9E\xD0\xB1\xD1\x89\xD0\xB5\xD0\xB5";  // "Общее"
      tx.exec(
          "INSERT INTO FileServerFolders (name, parent_id, fs_path, "
          "allowed_employee_ids, is_shared) VALUES (" +
          tx.quote(sharedPath) + ", NULL, " + tx.quote(sharedPath) +
          ", '[]', TRUE)");

      std::filesystem::create_directories(this->storageRoot_ / sharedPath, ec);
      if (ec) {
        tx.abort();
        return errors::New("Cannot create shared dir: " + ec.message());
      }
    }

    // Ensure "Вложения" (system attachments folder) exists
    const std::string attachmentsPath =
        "\xD0\x92\xD0\xBB\xD0\xBE\xD0\xB6\xD0\xB5\xD0\xBD\xD0\xB8\xD1\x8F";  // "Вложения"
    const auto attachResult = tx.exec(
        "SELECT folder_id FROM FileServerFolders "
        "WHERE name = " +
        tx.quote(attachmentsPath) + " AND parent_id IS NULL");

    if (attachResult.empty()) {
      tx.exec(
          "INSERT INTO FileServerFolders (name, parent_id, fs_path, "
          "allowed_employee_ids, is_shared) VALUES (" +
          tx.quote(attachmentsPath) + ", NULL, " +
          tx.quote(attachmentsPath) + ", '[]', FALSE)");
    }

    std::filesystem::create_directories(this->storageRoot_ / attachmentsPath, ec);
    if (ec) {
      tx.abort();
      return errors::New("Cannot create attachments dir: " + ec.message());
    }

    // Ensure avatars subfolder exists on disk
    std::filesystem::create_directories(
        this->storageRoot_ / attachmentsPath / "avatars", ec);
    if (ec) {
      tx.abort();
      return errors::New("Cannot create avatars dir: " + ec.message());
    }

    tx.commit();
    logger->Info("Storage ready at: " + this->storageRoot_.string());
  } catch (const std::exception& e) {
    return errors::New(std::string("Init failed: ") + e.what());
  }

  return nullptr;
}

// ── Private helpers
// ───────────────────────────────────────────────────────────

bool FileManagerServiceImpl::hasAccess(int32_t userId,
                                       const pqxx::row& folderRow) {
  if (folderRow["is_shared"].as<bool>()) {
    return true;
  }
  try {
    const auto arr =
        nlohmann::json::parse(folderRow["allowed_employee_ids"].c_str());
    if (arr.is_array()) {
      for (const auto& id : arr) {
        if (id.is_number_integer() && id.get<int32_t>() == userId) {
          return true;
        }
      }
    }
  } catch (...) {
  }
  return false;
}

std::string FileManagerServiceImpl::uniqueFileName(
    const std::filesystem::path& dir, const std::string& name) {
  if (!std::filesystem::exists(dir / name)) {
    return name;
  }
  const auto stem = std::filesystem::path(name).stem().string();
  const auto ext = std::filesystem::path(name).extension().string();
  for (int i = 1; i < 10000; ++i) {
    const auto candidate = stem + "_" + std::to_string(i) + ext;
    if (!std::filesystem::exists(dir / candidate)) {
      return candidate;
    }
  }
  return name;
}

std::string FileManagerServiceImpl::generateAdminToken() {
  std::random_device rd;
  std::mt19937_64 gen(rd());
  std::uniform_int_distribution<uint64_t> dist;
  std::ostringstream oss;
  for (int i = 0; i < 4; ++i) {
    oss << std::hex << std::setfill('0') << std::setw(16) << dist(gen);
  }
  return oss.str();
}

void FileManagerServiceImpl::fillFolderInfo(fileManager::FolderInfo* info,
                                            const pqxx::row& row) {
  info->set_folder_id(row["folder_id"].as<int64_t>());
  info->set_name(row["name"].c_str());
  info->set_parent_id(
      row["parent_id"].is_null() ? 0 : row["parent_id"].as<int64_t>());
  info->set_fs_path(row["fs_path"].c_str());
  info->set_is_shared(row["is_shared"].as<bool>());
  try {
    const auto arr = nlohmann::json::parse(row["allowed_employee_ids"].c_str());
    if (arr.is_array()) {
      for (const auto& id : arr) {
        if (id.is_number_integer()) {
          info->add_allowed_employee_ids(id.get<int32_t>());
        }
      }
    }
  } catch (...) {
  }
}

// ── User RPCs
// ─────────────────────────────────────────────────────────────────

grpc::Status FileManagerServiceImpl::GetAccessibleFolders(
    grpc::ServerContext*, const fileManager::GetFoldersRequest* req,
    fileManager::FolderList* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "GetFolders";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};
    const auto result = tx.exec(
        "SELECT folder_id, name, parent_id, fs_path, allowed_employee_ids, "
        "is_shared FROM FileServerFolders ORDER BY name");
    tx.commit();
    for (const auto& row : result) {
      if (this->hasAccess(req->user_id(), row)) {
        this->fillFolderInfo(res->add_folders(), row);
      }
    }
  } catch (const std::exception& e) {
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

grpc::Status FileManagerServiceImpl::GetFolderContents(
    grpc::ServerContext*, const fileManager::GetFolderContentsRequest* req,
    fileManager::FolderContents* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "GetFolderContents";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};

    const auto folderRows = tx.exec(
        "SELECT folder_id, name, parent_id, fs_path, allowed_employee_ids, "
        "is_shared FROM FileServerFolders WHERE folder_id = " +
        tx.quote(req->folder_id()));

    if (folderRows.empty()) {
      res->set_error("Folder not found");
      return grpc::Status::OK;
    }
    if (!this->hasAccess(req->user_id(), folderRows[0])) {
      res->set_error("Access denied");
      return grpc::Status::OK;
    }

    const auto subfolderRows = tx.exec(
        "SELECT folder_id, name, parent_id, fs_path, allowed_employee_ids, "
        "is_shared FROM FileServerFolders WHERE parent_id = " +
        tx.quote(req->folder_id()) + " ORDER BY name");

    for (const auto& row : subfolderRows) {
      if (this->hasAccess(req->user_id(), row)) {
        this->fillFolderInfo(res->add_subfolders(), row);
      }
    }

    const auto fileRows = tx.exec(
        "SELECT file_id, folder_id, name, fs_path, size_bytes, uploaded_by, "
        "uploaded_at "
        "FROM FileServerFiles WHERE folder_id = " +
        tx.quote(req->folder_id()) + " ORDER BY name");

    for (const auto& row : fileRows) {
      auto* fi = res->add_files();
      fi->set_file_id(row["file_id"].as<int64_t>());
      fi->set_folder_id(row["folder_id"].as<int64_t>());
      fi->set_name(row["name"].c_str());
      fi->set_fs_path(row["fs_path"].c_str());
      fi->set_size_bytes(row["size_bytes"].as<int64_t>());
      fi->set_uploaded_by(row["uploaded_by"].as<int32_t>());
      fi->set_uploaded_at(row["uploaded_at"].as<int64_t>());
    }
    tx.commit();
  } catch (const std::exception& e) {
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

grpc::Status FileManagerServiceImpl::RegisterUpload(
    grpc::ServerContext*, const fileManager::RegisterUploadRequest* req,
    fileManager::RegisterUploadResponse* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "RegisterUpload";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};

    const auto folderRows = tx.exec(
        "SELECT folder_id, name, parent_id, fs_path, allowed_employee_ids, "
        "is_shared FROM FileServerFolders WHERE folder_id = " +
        tx.quote(req->folder_id()));

    if (folderRows.empty()) {
      res->set_error("Folder not found");
      return grpc::Status::OK;
    }
    if (!this->hasAccess(req->user_id(), folderRows[0])) {
      res->set_error("Access denied");
      return grpc::Status::OK;
    }

    const auto result = tx.exec(
        "INSERT INTO FileServerFiles "
        "(folder_id, name, fs_path, size_bytes, uploaded_by, uploaded_at) VALUES (" +
        tx.quote(req->folder_id()) + ", " + tx.quote(req->file_name()) + ", " +
        tx.quote(req->fs_path()) + ", " + tx.quote(req->size_bytes()) + ", " +
        tx.quote(req->user_id()) + ", " +
        "EXTRACT(EPOCH FROM NOW())::BIGINT) RETURNING file_id");

    tx.commit();
    res->set_file_id(result[0]["file_id"].as<int64_t>());
  } catch (const std::exception& e) {
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

grpc::Status FileManagerServiceImpl::GetFileInfo(
    grpc::ServerContext*, const fileManager::GetFileInfoRequest* req,
    fileManager::FileDownloadInfo* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "GetFileInfo";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};
    const auto fileRows = tx.exec(
        "SELECT file_id, name, fs_path, size_bytes, folder_id "
        "FROM FileServerFiles WHERE file_id = " +
        tx.quote(req->file_id()));

    if (fileRows.empty()) {
      res->set_error("File not found");
      return grpc::Status::OK;
    }

    const auto folderId = fileRows[0]["folder_id"].as<int64_t>();
    const auto folderRows = tx.exec(
        "SELECT folder_id, name, parent_id, fs_path, allowed_employee_ids, "
        "is_shared FROM FileServerFolders WHERE folder_id = " +
        tx.quote(folderId));

    if (folderRows.empty() || !this->hasAccess(req->user_id(), folderRows[0])) {
      res->set_error("Access denied");
      return grpc::Status::OK;
    }
    tx.commit();

    res->set_fs_path(fileRows[0]["fs_path"].c_str());
    res->set_file_name(fileRows[0]["name"].c_str());
    res->set_size_bytes(fileRows[0]["size_bytes"].as<int64_t>());
  } catch (const std::exception& e) {
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

grpc::Status FileManagerServiceImpl::DeleteFile(
    grpc::ServerContext*, const fileManager::DeleteFileRequest* req,
    fileManager::StatusResponse* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "DeleteFile";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_ok(false);
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};
    const auto fileRows = tx.exec(
        "SELECT file_id, name, fs_path, folder_id FROM FileServerFiles "
        "WHERE file_id = " +
        tx.quote(req->file_id()));

    if (fileRows.empty()) {
      res->set_ok(false);
      res->set_error("File not found");
      return grpc::Status::OK;
    }

    const auto folderId = fileRows[0]["folder_id"].as<int64_t>();
    const auto fsPath = std::string(fileRows[0]["fs_path"].c_str());
    const auto folderRows = tx.exec(
        "SELECT folder_id, name, parent_id, fs_path, allowed_employee_ids, "
        "is_shared FROM FileServerFolders WHERE folder_id = " +
        tx.quote(folderId));

    if (folderRows.empty() || !this->hasAccess(req->user_id(), folderRows[0])) {
      res->set_ok(false);
      res->set_error("Access denied");
      return grpc::Status::OK;
    }

    tx.exec("DELETE FROM FileServerFiles WHERE file_id = " +
            tx.quote(req->file_id()));
    tx.commit();

    std::error_code ec;
    std::filesystem::remove(this->storageRoot_ / fsPath, ec);

    res->set_ok(true);
    logger->Info("Deleted file_id=" + std::to_string(req->file_id()));
  } catch (const std::exception& e) {
    res->set_ok(false);
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

grpc::Status FileManagerServiceImpl::LogAction(
    grpc::ServerContext*, const fileManager::LogActionRequest* req,
    fileManager::StatusResponse* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "LogAction";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_ok(false);
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};
    const auto fileIdSql =
        req->file_id() > 0 ? tx.quote(req->file_id()) : std::string("NULL");
    const auto folderIdSql =
        req->folder_id() > 0 ? tx.quote(req->folder_id()) : std::string("NULL");
    tx.exec(
        "INSERT INTO FileServerAuditLog "
        "(employee_id, action, file_id, folder_id, file_name) VALUES (" +
        tx.quote(req->employee_id()) + ", " + tx.quote(req->action()) + ", " +
        fileIdSql + ", " + folderIdSql + ", " + tx.quote(req->file_name()) +
        ")");
    tx.commit();
    res->set_ok(true);
  } catch (const std::exception& e) {
    res->set_ok(false);
    logger->Error(std::string("LogAction failed: ") + e.what());
  }
  return grpc::Status::OK;
}

// ── Admin RPCs
// ────────────────────────────────────────────────────────────────

grpc::Status FileManagerServiceImpl::AdminLogin(
    grpc::ServerContext*, const fileManager::AdminLoginRequest* req,
    fileManager::AdminLoginResponse* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "AdminLogin";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};

    // Подгружаем учётную запись по email — пароль сверяем через PBKDF2
    // (legacy plaintext поддерживается в Verify для миграции)
    const auto result = tx.exec(
        "SELECT admin_id, full_name, password_hash FROM Admins WHERE email = " +
        tx.quote(req->email()));

    if (result.empty()) {
      tx.commit();
      res->set_error("Invalid credentials");
      return grpc::Status::OK;
    }

    const auto storedHash = std::string(result[0]["password_hash"].c_str());
    if (!webCore::PasswordHasher::Verify(req->password_hash(), storedHash)) {
      tx.commit();
      res->set_error("Invalid credentials");
      return grpc::Status::OK;
    }

    const auto adminId = result[0]["admin_id"].as<int32_t>();
    const auto fullName = std::string(result[0]["full_name"].c_str());

    // Миграция: если пароль хранился в открытом виде — пересохраним в PBKDF2
    if (!webCore::PasswordHasher::IsHashed(storedHash)) {
      auto [upgraded, hashErr] =
          webCore::PasswordHasher::Hash(req->password_hash());
      if (!hashErr) {
        tx.exec("UPDATE Admins SET password_hash = " + tx.quote(upgraded) +
                " WHERE admin_id = " + tx.quote(adminId));
        logger->Info("Upgraded legacy admin password to PBKDF2 for admin_id=" +
                     std::to_string(adminId));
      }
    }

    const auto token = this->generateAdminToken();

    tx.exec(
        "INSERT INTO AdminSessions (admin_id, token, created_at, expires_at) "
        "VALUES (" +
        tx.quote(adminId) + ", " + tx.quote(token) +
        ", EXTRACT(EPOCH FROM NOW())::bigint"
        ", EXTRACT(EPOCH FROM NOW() + INTERVAL '8 hours')::bigint)");
    tx.commit();

    res->set_admin_id(adminId);
    res->set_full_name(fullName);
    res->set_token(token);
    logger->Info("Admin logged in: " + req->email());
  } catch (const std::exception& e) {
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

grpc::Status FileManagerServiceImpl::ValidateAdminToken(
    grpc::ServerContext*, const fileManager::ValidateTokenRequest* req,
    fileManager::AdminLoginResponse* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "ValidateAdminToken";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};
    const auto result = tx.exec(
        "SELECT s.admin_id, a.full_name, s.token "
        "FROM AdminSessions s JOIN Admins a ON a.admin_id = s.admin_id "
        "WHERE s.token = " +
        tx.quote(req->token()) +
        " AND s.expires_at > EXTRACT(EPOCH FROM NOW())::bigint");
    tx.commit();

    if (result.empty()) {
      res->set_error("Token invalid or expired");
      return grpc::Status::OK;
    }

    res->set_admin_id(result[0]["admin_id"].as<int32_t>());
    res->set_full_name(result[0]["full_name"].c_str());
    res->set_token(result[0]["token"].c_str());
  } catch (const std::exception& e) {
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

grpc::Status FileManagerServiceImpl::GetAllFolders(
    grpc::ServerContext*, const fileManager::EmptyRequest*,
    fileManager::FolderList* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "GetAllFolders";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};
    const auto result = tx.exec(
        "SELECT folder_id, name, parent_id, fs_path, allowed_employee_ids, "
        "is_shared FROM FileServerFolders ORDER BY fs_path");
    tx.commit();
    for (const auto& row : result) {
      this->fillFolderInfo(res->add_folders(), row);
    }
  } catch (const std::exception& e) {
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

grpc::Status FileManagerServiceImpl::CreateFolder(
    grpc::ServerContext*, const fileManager::CreateFolderRequest* req,
    fileManager::FolderResponse* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "CreateFolder";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};

    std::string fsPath;
    bool effectiveIsShared = req->is_shared();
    nlohmann::json allowedArr = nlohmann::json::array();
    for (const auto id : req->allowed_employee_ids()) {
      allowedArr.push_back(id);
    }

    if (req->parent_id() > 0) {
      const auto parentRows = tx.exec(
          "SELECT fs_path, is_shared, allowed_employee_ids FROM "
          "FileServerFolders WHERE folder_id = " +
          tx.quote(req->parent_id()));
      if (parentRows.empty()) {
        res->set_error("Parent folder not found");
        return grpc::Status::OK;
      }
      fsPath =
          std::string(parentRows[0]["fs_path"].c_str()) + "/" + req->name();

      if (parentRows[0]["is_shared"].as<bool>()) {
        effectiveIsShared = true;
      }
      try {
        const auto parentAllowed = nlohmann::json::parse(
            parentRows[0]["allowed_employee_ids"].c_str());
        if (parentAllowed.is_array()) {
          for (const auto& pid : parentAllowed) {
            if (!pid.is_number_integer()) {
              continue;
            }
            bool already = false;
            for (const auto& existing : allowedArr) {
              if (existing == pid) {
                already = true;
                break;
              }
            }
            if (!already) {
              allowedArr.push_back(pid);
            }
          }
        }
      } catch (...) {
      }
    } else {
      fsPath = req->name();
    }

    const auto parentIdSql =
        req->parent_id() > 0 ? tx.quote(req->parent_id()) : std::string("NULL");
    const auto result = tx.exec(
        "INSERT INTO FileServerFolders "
        "(name, parent_id, fs_path, allowed_employee_ids, is_shared) VALUES (" +
        tx.quote(req->name()) + ", " + parentIdSql + ", " + tx.quote(fsPath) +
        ", " + tx.quote(allowedArr.dump()) + "::jsonb, " +
        (effectiveIsShared ? "TRUE" : "FALSE") +
        ") RETURNING folder_id, name, parent_id, fs_path, "
        "allowed_employee_ids, is_shared");

    std::error_code ec;
    std::filesystem::create_directories(this->storageRoot_ / fsPath, ec);
    if (ec) {
      tx.abort();
      res->set_error("Cannot create directory: " + ec.message());
      return grpc::Status::OK;
    }

    tx.exec(
        "INSERT INTO AdminAuditLog (admin_id, action, folder_id, details, "
        "logged_at) "
        "VALUES (" +
        tx.quote(req->admin_id()) + ", 'create_folder', " +
        tx.quote(result[0]["folder_id"].as<int64_t>()) + ", " +
        tx.quote("Created: " + req->name()) +
        ", "
        "EXTRACT(EPOCH FROM NOW())::bigint)");

    tx.commit();
    this->fillFolderInfo(res->mutable_folder(), result[0]);
    logger->Info("Created folder: " + req->name());
  } catch (const std::exception& e) {
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

grpc::Status FileManagerServiceImpl::EditFolder(
    grpc::ServerContext*, const fileManager::EditFolderRequest* req,
    fileManager::FolderResponse* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "EditFolder";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};
    const auto existing = tx.exec(
        "SELECT folder_id, name, parent_id, fs_path FROM FileServerFolders "
        "WHERE folder_id = " +
        tx.quote(req->folder_id()));

    if (existing.empty()) {
      res->set_error("Folder not found");
      return grpc::Status::OK;
    }

    const auto oldFsPath = std::string(existing[0]["fs_path"].c_str());
    const auto oldName = std::string(existing[0]["name"].c_str());
    const auto parentId = existing[0]["parent_id"].is_null()
                              ? int64_t{0}
                              : existing[0]["parent_id"].as<int64_t>();

    std::string newFsPath;
    if (parentId > 0) {
      const auto parentRows =
          tx.exec("SELECT fs_path FROM FileServerFolders WHERE folder_id = " +
                  tx.quote(parentId));
      newFsPath = parentRows.empty()
                      ? req->new_name()
                      : (std::string(parentRows[0]["fs_path"].c_str()) + "/" +
                         req->new_name());
    } else {
      newFsPath = req->new_name();
    }

    nlohmann::json allowedArr = nlohmann::json::array();
    for (const auto id : req->allowed_employee_ids()) {
      allowedArr.push_back(id);
    }

    tx.exec("UPDATE FileServerFolders SET name = " + tx.quote(req->new_name()) +
            ", fs_path = " + tx.quote(newFsPath) + ", allowed_employee_ids = " +
            tx.quote(allowedArr.dump()) + "::jsonb" +
            ", is_shared = " + (req->is_shared() ? "TRUE" : "FALSE") +
            ", updated_at = CURRENT_TIMESTAMP WHERE folder_id = " +
            tx.quote(req->folder_id()));

    if (oldName != req->new_name()) {
      std::error_code ec;
      const auto oldPath = this->storageRoot_ / oldFsPath;
      const auto newPath = this->storageRoot_ / newFsPath;
      if (std::filesystem::exists(oldPath)) {
        std::filesystem::rename(oldPath, newPath, ec);
      } else {
        std::filesystem::create_directories(newPath, ec);
      }
    }

    tx.exec(
        "INSERT INTO AdminAuditLog (admin_id, action, folder_id, details, "
        "logged_at) "
        "VALUES (" +
        tx.quote(req->admin_id()) + ", 'edit_folder', " +
        tx.quote(req->folder_id()) + ", " +
        tx.quote(oldName + " -> " + req->new_name()) +
        ", "
        "EXTRACT(EPOCH FROM NOW())::bigint)");

    tx.commit();

    pqxx::work tx2{*this->dbConnection_};
    const auto updated = tx2.exec(
        "SELECT folder_id, name, parent_id, fs_path, allowed_employee_ids, "
        "is_shared FROM FileServerFolders WHERE folder_id = " +
        tx2.quote(req->folder_id()));
    tx2.commit();

    if (!updated.empty()) {
      this->fillFolderInfo(res->mutable_folder(), updated[0]);
    }
    logger->Info("Edited folder_id=" + std::to_string(req->folder_id()));
  } catch (const std::exception& e) {
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

grpc::Status FileManagerServiceImpl::DeleteFolder(
    grpc::ServerContext*, const fileManager::DeleteFolderRequest* req,
    fileManager::StatusResponse* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "DeleteFolder";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_ok(false);
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};
    const auto existing = tx.exec(
        "SELECT folder_id, name, fs_path FROM FileServerFolders "
        "WHERE folder_id = " +
        tx.quote(req->folder_id()));

    if (existing.empty()) {
      res->set_ok(false);
      res->set_error("Folder not found");
      return grpc::Status::OK;
    }

    const auto fsPath = std::string(existing[0]["fs_path"].c_str());
    const auto name = std::string(existing[0]["name"].c_str());

    tx.exec(
        "INSERT INTO AdminAuditLog (admin_id, action, folder_id, details, "
        "logged_at) "
        "VALUES (" +
        tx.quote(req->admin_id()) + ", 'delete_folder', " +
        tx.quote(req->folder_id()) + ", " + tx.quote("Deleted: " + name) +
        ", "
        "EXTRACT(EPOCH FROM NOW())::bigint)");

    tx.exec("DELETE FROM FileServerFolders WHERE folder_id = " +
            tx.quote(req->folder_id()));
    tx.commit();

    std::error_code ec;
    std::filesystem::remove_all(this->storageRoot_ / fsPath, ec);

    res->set_ok(true);
    logger->Info("Deleted folder: " + name);
  } catch (const std::exception& e) {
    res->set_ok(false);
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

grpc::Status FileManagerServiceImpl::GetEmployees(
    grpc::ServerContext*, const fileManager::EmptyRequest*,
    fileManager::EmployeeList* res) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "GetEmployees";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->dbConnection_ || !this->dbConnection_->is_open()) {
    res->set_error("DB not available");
    return grpc::Status::OK;
  }
  try {
    std::lock_guard<std::mutex> lock(this->dbMutex_);
    pqxx::work tx{*this->dbConnection_};
    const auto result = tx.exec(
        "SELECT employee_id, full_name FROM Employees "
        "WHERE status = "
        "'\xD1\x80\xD0\xB0\xD0\xB1\xD0\xBE\xD1\x82\xD0\xB0\xD0\xB5\xD1\x82'"
        " ORDER BY full_name");
    tx.commit();
    for (const auto& row : result) {
      auto* emp = res->add_employees();
      emp->set_employee_id(row["employee_id"].as<int32_t>());
      emp->set_full_name(row["full_name"].c_str());
    }
  } catch (const std::exception& e) {
    res->set_error(e.what());
    logger->Error(e.what());
  }
  return grpc::Status::OK;
}

// =============================================================================
// FileManagerServer
// =============================================================================

std::tuple<FileManagerServerPtr, error> FileManagerServer::Create(
    const std::string& address, const std::string& dbConnectionString,
    const std::string& storageRoot) {
  kvalog::Logger::Context context;
  context.appName = "fileMgr";
  context.moduleName = "Server";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  auto server = std::shared_ptr<FileManagerServer>(new FileManagerServer());
  server->serviceImpl_ =
      std::make_unique<FileManagerServiceImpl>(dbConnectionString, storageRoot);

  const auto initErr = server->serviceImpl_->Init();
  if (initErr) {
    logger->Warning("Storage init warning: " + initErr->What());
  }

  grpc::ServerBuilder builder;
  builder.AddListeningPort(address, grpc::InsecureServerCredentials());
  builder.RegisterService(server->serviceImpl_.get());
  server->server_ = builder.BuildAndStart();

  if (!server->server_) {
    return {
        nullptr,
        errors::New("Failed to build file manager gRPC server at " + address)};
  }

  logger->Info("File manager gRPC server started on " + address);
  return {server, nullptr};
}

void FileManagerServer::Wait() {
  if (this->server_) {
    this->server_->Wait();
  }
}

void FileManagerServer::Shutdown() {
  if (this->server_) {
    this->server_->Shutdown();
  }
}

error RunFileManagerServer(const std::string& address,
                           const std::string& dbConnectionString,
                           const std::string& storageRoot,
                           const std::atomic<bool>& shutdownFlag) {
  auto [serverPtr, err] =
      FileManagerServer::Create(address, dbConnectionString, storageRoot);
  if (err) {
    return errors::Wrap(err, "RunFileManagerServer");
  }

  while (!shutdownFlag.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }

  serverPtr->Shutdown();
  return nullptr;
}

}  // namespace fileMgr
