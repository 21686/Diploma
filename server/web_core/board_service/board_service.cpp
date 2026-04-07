#include "board_service.hpp"

#include <iostream>

namespace boardSvc {

// ── Helpers
// ───────────────────────────────────────────────────────────────────

static int64_t nowUnix() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

// ─────────────────────────────────────────────────────────────────────────────
// BoardService (gRPC client)
// ─────────────────────────────────────────────────────────────────────────────

BoardService::BoardService(std::shared_ptr<grpc::Channel> channel) {
  this->stub = board::BoardService::NewStub(channel);
}

std::tuple<BoardServicePtr, error> BoardService::Create(
    const std::string& grpcAddress) {
  if (grpcAddress.empty()) {
    return {nullptr, errors::New("gRPC address must not be empty")};
  }
  auto channel =
      grpc::CreateChannel(grpcAddress, grpc::InsecureChannelCredentials());
  return {std::make_shared<BoardService>(std::move(channel)), nullptr};
}

// ── Board operations
// ──────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> BoardService::GetBoards(int32_t userId) {
  grpc::ClientContext ctx;
  board::GetBoardsRequest req;
  req.set_user_id(userId);

  board::BoardList res;
  const auto status = this->stub->GetBoards(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  nlohmann::json boards = nlohmann::json::array();
  for (const auto& b : res.boards()) {
    nlohmann::json memberIds = nlohmann::json::array();
    for (auto id : b.member_ids()) {
      memberIds.push_back(id);
    }
    nlohmann::json adminIds = nlohmann::json::array();
    for (auto id : b.admin_ids()) {
      adminIds.push_back(id);
    }
    boards.push_back({{"board_id", b.board_id()},
                      {"name", b.name()},
                      {"member_ids", memberIds},
                      {"admin_ids", adminIds},
                      {"created_at", b.created_at()}});
  }
  return {boards, nullptr};
}

std::tuple<nlohmann::json, error> BoardService::GetBoard(int64_t boardId,
                                                         int32_t userId) {
  grpc::ClientContext ctx;
  board::GetBoardRequest req;
  req.set_board_id(boardId);
  req.set_user_id(userId);

  board::BoardContents res;
  const auto status = this->stub->GetBoard(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  const auto& b = res.board();
  nlohmann::json memberIds = nlohmann::json::array();
  for (auto id : b.member_ids()) {
    memberIds.push_back(id);
  }
  nlohmann::json adminIds = nlohmann::json::array();
  for (auto id : b.admin_ids()) {
    adminIds.push_back(id);
  }

  nlohmann::json columns = nlohmann::json::array();
  for (const auto& col : res.columns()) {
    columns.push_back({{"column_id", col.column_id()},
                       {"board_id", col.board_id()},
                       {"name", col.name()},
                       {"position", col.position()}});
  }

  nlohmann::json cards = nlohmann::json::array();
  for (const auto& card : res.cards()) {
    cards.push_back({{"card_id", card.card_id()},
                     {"column_id", card.column_id()},
                     {"board_id", card.board_id()},
                     {"title", card.title()},
                     {"description", card.description()},
                     {"priority", card.priority()},
                     {"deadline", card.deadline()},
                     {"assignee_id", card.assignee_id()},
                     {"creator_id", card.creator_id()},
                     {"position", card.position()},
                     {"created_at", card.created_at()}});
  }

  nlohmann::json members = nlohmann::json::array();
  for (const auto& m : res.members()) {
    members.push_back(
        {{"employee_id", m.employee_id()}, {"full_name", m.full_name()}});
  }

  nlohmann::json result = {{"board",
                            {{"board_id", b.board_id()},
                             {"name", b.name()},
                             {"member_ids", memberIds},
                             {"admin_ids", adminIds},
                             {"created_at", b.created_at()}}},
                           {"columns", columns},
                           {"cards", cards},
                           {"members", members}};

  return {result, nullptr};
}

std::tuple<nlohmann::json, error> BoardService::CreateBoard(
    const std::string& name, const std::vector<int32_t>& memberIds,
    const std::vector<int32_t>& adminIds, int32_t creatorId) {
  grpc::ClientContext ctx;
  board::CreateBoardRequest req;
  req.set_name(name);
  req.set_creator_id(creatorId);
  for (auto id : memberIds) {
    req.add_member_ids(id);
  }
  for (auto id : adminIds) {
    req.add_admin_ids(id);
  }

  board::BoardResponse res;
  const auto status = this->stub->CreateBoard(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  const auto& b = res.board();
  return {nlohmann::json{{"board_id", b.board_id()},
                         {"name", b.name()},
                         {"created_at", b.created_at()}},
          nullptr};
}

std::tuple<nlohmann::json, error> BoardService::UpdateBoard(
    int64_t boardId, const std::string& name,
    const std::vector<int32_t>& memberIds, const std::vector<int32_t>& adminIds,
    int32_t userId) {
  grpc::ClientContext ctx;
  board::UpdateBoardRequest req;
  req.set_board_id(boardId);
  req.set_name(name);
  req.set_user_id(userId);
  for (auto id : memberIds) {
    req.add_member_ids(id);
  }
  for (auto id : adminIds) {
    req.add_admin_ids(id);
  }

  board::BoardResponse res;
  const auto status = this->stub->UpdateBoard(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  const auto& b = res.board();
  return {nlohmann::json{{"board_id", b.board_id()}, {"name", b.name()}},
          nullptr};
}

error BoardService::DeleteBoard(int64_t boardId, int32_t userId) {
  grpc::ClientContext ctx;
  board::DeleteBoardRequest req;
  req.set_board_id(boardId);
  req.set_user_id(userId);

  board::StatusResponse res;
  const auto status = this->stub->DeleteBoard(&ctx, req, &res);
  if (!status.ok()) {
    return errors::New(status.error_message());
  }
  if (!res.ok()) {
    return errors::New(res.error());
  }
  return nullptr;
}

// ── Column operations
// ─────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> BoardService::CreateColumn(
    int64_t boardId, const std::string& name, int32_t userId) {
  grpc::ClientContext ctx;
  board::CreateColumnRequest req;
  req.set_board_id(boardId);
  req.set_name(name);
  req.set_user_id(userId);

  board::ColumnResponse res;
  const auto status = this->stub->CreateColumn(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  const auto& col = res.column();
  return {nlohmann::json{{"column_id", col.column_id()},
                         {"board_id", col.board_id()},
                         {"name", col.name()},
                         {"position", col.position()}},
          nullptr};
}

std::tuple<nlohmann::json, error> BoardService::UpdateColumn(
    int64_t columnId, int64_t boardId, const std::string& name,
    int32_t userId) {
  grpc::ClientContext ctx;
  board::UpdateColumnRequest req;
  req.set_column_id(columnId);
  req.set_board_id(boardId);
  req.set_name(name);
  req.set_user_id(userId);

  board::ColumnResponse res;
  const auto status = this->stub->UpdateColumn(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  const auto& col = res.column();
  return {nlohmann::json{{"column_id", col.column_id()},
                         {"board_id", col.board_id()},
                         {"name", col.name()},
                         {"position", col.position()}},
          nullptr};
}

error BoardService::DeleteColumn(int64_t columnId, int64_t boardId,
                                 int32_t userId) {
  grpc::ClientContext ctx;
  board::DeleteColumnRequest req;
  req.set_column_id(columnId);
  req.set_board_id(boardId);
  req.set_user_id(userId);

  board::StatusResponse res;
  const auto status = this->stub->DeleteColumn(&ctx, req, &res);
  if (!status.ok()) {
    return errors::New(status.error_message());
  }
  if (!res.ok()) {
    return errors::New(res.error());
  }
  return nullptr;
}

// ── Card operations
// ───────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> BoardService::CreateCard(
    int64_t columnId, int64_t boardId, const std::string& title,
    const std::string& description, const std::string& priority,
    int64_t deadline, int32_t assigneeId, int32_t creatorId) {
  grpc::ClientContext ctx;
  board::CreateCardRequest req;
  req.set_column_id(columnId);
  req.set_board_id(boardId);
  req.set_title(title);
  req.set_description(description);
  req.set_priority(priority.empty() ? "medium" : priority);
  req.set_deadline(deadline);
  req.set_assignee_id(assigneeId);
  req.set_creator_id(creatorId);

  board::CardResponse res;
  const auto status = this->stub->CreateCard(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  const auto& card = res.card();
  return {nlohmann::json{{"card_id", card.card_id()},
                         {"column_id", card.column_id()},
                         {"board_id", card.board_id()},
                         {"title", card.title()},
                         {"description", card.description()},
                         {"priority", card.priority()},
                         {"deadline", card.deadline()},
                         {"assignee_id", card.assignee_id()},
                         {"creator_id", card.creator_id()},
                         {"position", card.position()},
                         {"created_at", card.created_at()}},
          nullptr};
}

std::tuple<nlohmann::json, error> BoardService::UpdateCard(
    int64_t cardId, int64_t boardId, const std::string& title,
    const std::string& description, const std::string& priority,
    int64_t deadline, int32_t assigneeId, int32_t userId) {
  grpc::ClientContext ctx;
  board::UpdateCardRequest req;
  req.set_card_id(cardId);
  req.set_board_id(boardId);
  req.set_title(title);
  req.set_description(description);
  req.set_priority(priority.empty() ? "medium" : priority);
  req.set_deadline(deadline);
  req.set_assignee_id(assigneeId);
  req.set_user_id(userId);

  board::CardResponse res;
  const auto status = this->stub->UpdateCard(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  const auto& card = res.card();
  return {nlohmann::json{{"card_id", card.card_id()},
                         {"column_id", card.column_id()},
                         {"board_id", card.board_id()},
                         {"title", card.title()},
                         {"description", card.description()},
                         {"priority", card.priority()},
                         {"deadline", card.deadline()},
                         {"assignee_id", card.assignee_id()},
                         {"position", card.position()}},
          nullptr};
}

std::tuple<nlohmann::json, error> BoardService::MoveCard(int64_t cardId,
                                                         int64_t boardId,
                                                         int64_t newColumnId,
                                                         int32_t newPosition,
                                                         int32_t userId) {
  grpc::ClientContext ctx;
  board::MoveCardRequest req;
  req.set_card_id(cardId);
  req.set_board_id(boardId);
  req.set_new_column_id(newColumnId);
  req.set_new_position(newPosition);
  req.set_user_id(userId);

  board::CardResponse res;
  const auto status = this->stub->MoveCard(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  const auto& card = res.card();
  return {nlohmann::json{{"card_id", card.card_id()},
                         {"column_id", card.column_id()},
                         {"position", card.position()}},
          nullptr};
}

error BoardService::DeleteCard(int64_t cardId, int64_t boardId,
                               int32_t userId) {
  grpc::ClientContext ctx;
  board::DeleteCardRequest req;
  req.set_card_id(cardId);
  req.set_board_id(boardId);
  req.set_user_id(userId);

  board::StatusResponse res;
  const auto status = this->stub->DeleteCard(&ctx, req, &res);
  if (!status.ok()) {
    return errors::New(status.error_message());
  }
  if (!res.ok()) {
    return errors::New(res.error());
  }
  return nullptr;
}

std::tuple<nlohmann::json, error> BoardService::GetEmployees() {
  grpc::ClientContext ctx;
  board::EmptyRequest req;
  board::MemberList res;

  const auto status = this->stub->GetEmployees(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  nlohmann::json members = nlohmann::json::array();
  for (const auto& m : res.members()) {
    members.push_back({{"id", m.employee_id()}, {"full_name", m.full_name()}});
  }
  return {members, nullptr};
}

// ─────────────────────────────────────────────────────────────────────────────
// BoardServiceImpl (gRPC server)
// ─────────────────────────────────────────────────────────────────────────────

BoardServiceImpl::BoardServiceImpl(const std::string& dbConnectionString) {
  try {
    this->dbConnection = std::make_unique<pqxx::connection>(dbConnectionString);
  } catch (const std::exception& e) {
    std::println("[WARN] BoardService: DB connect failed: {}", e.what());
  }
}

error BoardServiceImpl::Init() {
  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return errors::New("Failed to open database connection");
  }
  return nullptr;
}

// ── Private helpers
// ───────────────────────────────────────────────────────────

bool BoardServiceImpl::isMember(int32_t userId, int64_t boardId,
                                pqxx::work& txn) {
  const auto res = txn.exec_params(
      "SELECT 1 FROM Boards WHERE board_id = $1 "
      "AND (member_ids @> $2::jsonb OR admin_ids @> $2::jsonb)",
      boardId, "[" + std::to_string(userId) + "]");
  return !res.empty();
}

bool BoardServiceImpl::isAdmin(int32_t userId, int64_t boardId,
                               pqxx::work& txn) {
  const auto res = txn.exec_params(
      "SELECT 1 FROM Boards WHERE board_id = $1 "
      "AND admin_ids @> $2::jsonb",
      boardId, "[" + std::to_string(userId) + "]");
  return !res.empty();
}

void BoardServiceImpl::logAction(int64_t boardId, int32_t employeeId,
                                 const std::string& action,
                                 const std::string& entityType,
                                 int64_t entityId, const std::string& details,
                                 pqxx::work& txn) {
  txn.exec_params(
      "INSERT INTO BoardAuditLog "
      "(board_id, employee_id, action, entity_type, entity_id, details, "
      "logged_at) "
      "VALUES ($1, $2, $3, $4, $5, $6, $7)",
      boardId, employeeId, action, entityType, entityId, details, nowUnix());
}

void BoardServiceImpl::fillBoard(board::BoardInfo* info, const pqxx::row& row) {
  info->set_board_id(row["board_id"].as<int64_t>());
  info->set_name(row["name"].as<std::string>());
  info->set_created_at(row["created_at"].as<int64_t>());

  try {
    const auto memberJson =
        nlohmann::json::parse(row["member_ids"].as<std::string>());
    for (auto id : memberJson) {
      info->add_member_ids(id.get<int32_t>());
    }
    const auto adminJson =
        nlohmann::json::parse(row["admin_ids"].as<std::string>());
    for (auto id : adminJson) {
      info->add_admin_ids(id.get<int32_t>());
    }
  } catch (...) {
  }
}

void BoardServiceImpl::fillColumn(board::ColumnInfo* info,
                                  const pqxx::row& row) {
  info->set_column_id(row["column_id"].as<int64_t>());
  info->set_board_id(row["board_id"].as<int64_t>());
  info->set_name(row["name"].as<std::string>());
  info->set_position(row["position"].as<int32_t>());
}

void BoardServiceImpl::fillCard(board::CardInfo* info, const pqxx::row& row) {
  info->set_card_id(row["card_id"].as<int64_t>());
  info->set_column_id(row["column_id"].as<int64_t>());
  info->set_board_id(row["board_id"].as<int64_t>());
  info->set_title(row["title"].as<std::string>());
  info->set_description(
      row["description"].is_null() ? "" : row["description"].as<std::string>());
  info->set_priority(row["priority"].as<std::string>());
  info->set_deadline(row["deadline"].is_null() ? 0
                                               : row["deadline"].as<int64_t>());
  info->set_assignee_id(
      row["assignee_id"].is_null() ? 0 : row["assignee_id"].as<int32_t>());
  info->set_creator_id(row["creator_id"].as<int32_t>());
  info->set_position(row["position"].as<int32_t>());
  info->set_created_at(row["created_at"].as<int64_t>());
}

// ── Board RPCs
// ────────────────────────────────────────────────────────────────

grpc::Status BoardServiceImpl::GetBoards(grpc::ServerContext* /*ctx*/,
                                         const board::GetBoardsRequest* req,
                                         board::BoardList* res) {
  try {
    pqxx::work txn(*this->dbConnection);
    const auto uid = std::to_string(req->user_id());
    const auto rows = txn.exec_params(
        "SELECT board_id, name, member_ids, admin_ids, created_at FROM Boards "
        "WHERE member_ids @> $1::jsonb OR admin_ids @> $1::jsonb "
        "ORDER BY created_at DESC",
        "[" + uid + "]");
    txn.commit();

    for (const auto& row : rows) {
      this->fillBoard(res->add_boards(), row);
    }
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::GetBoard(grpc::ServerContext* /*ctx*/,
                                        const board::GetBoardRequest* req,
                                        board::BoardContents* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isMember(req->user_id(), req->board_id(), txn)) {
      res->set_error("Access denied");
      return grpc::Status::OK;
    }

    const auto boardRows = txn.exec_params(
        "SELECT board_id, name, member_ids, admin_ids, created_at FROM Boards "
        "WHERE board_id = $1",
        req->board_id());
    if (boardRows.empty()) {
      res->set_error("Board not found");
      return grpc::Status::OK;
    }
    this->fillBoard(res->mutable_board(), boardRows[0]);

    const auto colRows = txn.exec_params(
        "SELECT column_id, board_id, name, position FROM BoardColumns "
        "WHERE board_id = $1 ORDER BY position",
        req->board_id());
    for (const auto& row : colRows) {
      this->fillColumn(res->add_columns(), row);
    }

    const auto cardRows = txn.exec_params(
        "SELECT card_id, column_id, board_id, title, description, priority, "
        "deadline, assignee_id, creator_id, position, created_at FROM "
        "BoardCards "
        "WHERE board_id = $1 ORDER BY column_id, position",
        req->board_id());
    for (const auto& row : cardRows) {
      this->fillCard(res->add_cards(), row);
    }

    // Load members info
    const auto& memberJson =
        nlohmann::json::parse(boardRows[0]["member_ids"].as<std::string>());
    const auto& adminJson =
        nlohmann::json::parse(boardRows[0]["admin_ids"].as<std::string>());

    std::vector<int32_t> allIds;
    for (auto id : memberJson) {
      allIds.push_back(id.get<int32_t>());
    }
    for (auto id : adminJson) {
      if (std::find(allIds.begin(), allIds.end(), id.get<int32_t>()) ==
          allIds.end()) {
        allIds.push_back(id.get<int32_t>());
      }
    }

    for (auto empId : allIds) {
      const auto empRows = txn.exec_params(
          "SELECT employee_id, full_name FROM Employees WHERE employee_id = $1",
          empId);
      if (!empRows.empty()) {
        auto* m = res->add_members();
        m->set_employee_id(empRows[0]["employee_id"].as<int32_t>());
        m->set_full_name(empRows[0]["full_name"].as<std::string>());
      }
    }

    txn.commit();
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::CreateBoard(grpc::ServerContext* /*ctx*/,
                                           const board::CreateBoardRequest* req,
                                           board::BoardResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    // Build member/admin JSON arrays; creator is always admin
    nlohmann::json memberArr = nlohmann::json::array();
    nlohmann::json adminArr = nlohmann::json::array();

    bool creatorInMembers = false;
    for (auto id : req->member_ids()) {
      memberArr.push_back(id);
      if (id == req->creator_id()) {
        creatorInMembers = true;
      }
    }
    if (!creatorInMembers) {
      memberArr.push_back(req->creator_id());
    }

    bool creatorInAdmins = false;
    for (auto id : req->admin_ids()) {
      adminArr.push_back(id);
      if (id == req->creator_id()) {
        creatorInAdmins = true;
      }
    }
    if (!creatorInAdmins) {
      adminArr.push_back(req->creator_id());
    }

    const auto boardRows = txn.exec_params(
        "INSERT INTO Boards (name, member_ids, admin_ids, created_at) "
        "VALUES ($1, $2::jsonb, $3::jsonb, $4) RETURNING board_id, name, "
        "member_ids, admin_ids, created_at",
        req->name(), memberArr.dump(), adminArr.dump(), nowUnix());

    const int64_t boardId = boardRows[0]["board_id"].as<int64_t>();

    // Create default columns
    const std::vector<std::string> defaultCols = {"Свободные задачи",
                                                  "В работе", "Выполнено"};
    for (int i = 0; i < static_cast<int>(defaultCols.size()); ++i) {
      txn.exec_params(
          "INSERT INTO BoardColumns (board_id, name, position) VALUES ($1, $2, "
          "$3)",
          boardId, defaultCols[i], i);
    }

    this->logAction(boardId, req->creator_id(), "create_board", "board",
                    boardId, "Created board: " + req->name(), txn);

    txn.commit();
    this->fillBoard(res->mutable_board(), boardRows[0]);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::UpdateBoard(grpc::ServerContext* /*ctx*/,
                                           const board::UpdateBoardRequest* req,
                                           board::BoardResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isAdmin(req->user_id(), req->board_id(), txn)) {
      res->set_error("Only board admins can update board settings");
      return grpc::Status::OK;
    }

    nlohmann::json memberArr = nlohmann::json::array();
    nlohmann::json adminArr = nlohmann::json::array();
    for (auto id : req->member_ids()) {
      memberArr.push_back(id);
    }
    for (auto id : req->admin_ids()) {
      adminArr.push_back(id);
    }

    const auto rows = txn.exec_params(
        "UPDATE Boards SET name = $1, member_ids = $2::jsonb, admin_ids = "
        "$3::jsonb "
        "WHERE board_id = $4 RETURNING board_id, name, member_ids, admin_ids, "
        "created_at",
        req->name(), memberArr.dump(), adminArr.dump(), req->board_id());

    if (rows.empty()) {
      res->set_error("Board not found");
      return grpc::Status::OK;
    }

    this->logAction(req->board_id(), req->user_id(), "update_board", "board",
                    req->board_id(), "Updated board: " + req->name(), txn);

    txn.commit();
    this->fillBoard(res->mutable_board(), rows[0]);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::DeleteBoard(grpc::ServerContext* /*ctx*/,
                                           const board::DeleteBoardRequest* req,
                                           board::StatusResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isAdmin(req->user_id(), req->board_id(), txn)) {
      res->set_error("Only board admins can delete the board");
      res->set_ok(false);
      return grpc::Status::OK;
    }

    txn.exec_params("DELETE FROM Boards WHERE board_id = $1", req->board_id());
    txn.commit();
    res->set_ok(true);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
    res->set_ok(false);
  }
  return grpc::Status::OK;
}

// ── Column RPCs
// ───────────────────────────────────────────────────────────────

grpc::Status BoardServiceImpl::CreateColumn(
    grpc::ServerContext* /*ctx*/, const board::CreateColumnRequest* req,
    board::ColumnResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isAdmin(req->user_id(), req->board_id(), txn)) {
      res->set_error("Only board admins can create columns");
      return grpc::Status::OK;
    }

    const auto posRow = txn.exec_params(
        "SELECT COALESCE(MAX(position), -1) + 1 AS pos FROM BoardColumns "
        "WHERE board_id = $1",
        req->board_id());
    const int32_t pos = posRow[0]["pos"].as<int32_t>();

    const auto rows = txn.exec_params(
        "INSERT INTO BoardColumns (board_id, name, position) VALUES ($1, $2, "
        "$3) "
        "RETURNING column_id, board_id, name, position",
        req->board_id(), req->name(), pos);

    this->logAction(req->board_id(), req->user_id(), "create_column", "column",
                    rows[0]["column_id"].as<int64_t>(),
                    "Created column: " + req->name(), txn);

    txn.commit();
    this->fillColumn(res->mutable_column(), rows[0]);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::UpdateColumn(
    grpc::ServerContext* /*ctx*/, const board::UpdateColumnRequest* req,
    board::ColumnResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isAdmin(req->user_id(), req->board_id(), txn)) {
      res->set_error("Only board admins can rename columns");
      return grpc::Status::OK;
    }

    const auto rows = txn.exec_params(
        "UPDATE BoardColumns SET name = $1 WHERE column_id = $2 AND board_id = "
        "$3 "
        "RETURNING column_id, board_id, name, position",
        req->name(), req->column_id(), req->board_id());

    if (rows.empty()) {
      res->set_error("Column not found");
      return grpc::Status::OK;
    }

    this->logAction(req->board_id(), req->user_id(), "update_column", "column",
                    req->column_id(), "Renamed column to: " + req->name(), txn);

    txn.commit();
    this->fillColumn(res->mutable_column(), rows[0]);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::DeleteColumn(
    grpc::ServerContext* /*ctx*/, const board::DeleteColumnRequest* req,
    board::StatusResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isAdmin(req->user_id(), req->board_id(), txn)) {
      res->set_error("Only board admins can delete columns");
      res->set_ok(false);
      return grpc::Status::OK;
    }

    txn.exec_params(
        "DELETE FROM BoardColumns WHERE column_id = $1 AND board_id = $2",
        req->column_id(), req->board_id());

    this->logAction(req->board_id(), req->user_id(), "delete_column", "column",
                    req->column_id(), "", txn);

    txn.commit();
    res->set_ok(true);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
    res->set_ok(false);
  }
  return grpc::Status::OK;
}

// ── Card RPCs
// ─────────────────────────────────────────────────────────────────

grpc::Status BoardServiceImpl::CreateCard(grpc::ServerContext* /*ctx*/,
                                          const board::CreateCardRequest* req,
                                          board::CardResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isMember(req->creator_id(), req->board_id(), txn)) {
      res->set_error("Access denied: not a board member");
      return grpc::Status::OK;
    }

    const auto posRow = txn.exec_params(
        "SELECT COALESCE(MAX(position), -1) + 1 AS pos FROM BoardCards "
        "WHERE column_id = $1",
        req->column_id());
    const int32_t pos = posRow[0]["pos"].as<int32_t>();

    const std::string priority =
        req->priority().empty() ? "medium" : req->priority();
    const int32_t assigneeId = req->assignee_id();

    pqxx::result rows;
    if (assigneeId > 0) {
      rows = txn.exec_params(
          "INSERT INTO BoardCards (column_id, board_id, title, description, "
          "priority, deadline, assignee_id, creator_id, position, created_at) "
          "VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10) "
          "RETURNING card_id, column_id, board_id, title, description, "
          "priority, "
          "deadline, assignee_id, creator_id, position, created_at",
          req->column_id(), req->board_id(), req->title(), req->description(),
          priority, req->deadline() > 0 ? std::optional<int64_t>{req->deadline()} : std::nullopt,
          assigneeId, req->creator_id(), pos, nowUnix());
    } else {
      rows = txn.exec_params(
          "INSERT INTO BoardCards (column_id, board_id, title, description, "
          "priority, deadline, assignee_id, creator_id, position, created_at) "
          "VALUES ($1, $2, $3, $4, $5, $6, NULL, $7, $8, $9) "
          "RETURNING card_id, column_id, board_id, title, description, "
          "priority, "
          "deadline, assignee_id, creator_id, position, created_at",
          req->column_id(), req->board_id(), req->title(), req->description(),
          priority, req->deadline() > 0 ? std::optional<int64_t>{req->deadline()} : std::nullopt,
          req->creator_id(), pos, nowUnix());
    }

    this->logAction(req->board_id(), req->creator_id(), "create_card", "card",
                    rows[0]["card_id"].as<int64_t>(),
                    "Created card: " + req->title(), txn);

    txn.commit();
    this->fillCard(res->mutable_card(), rows[0]);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::UpdateCard(grpc::ServerContext* /*ctx*/,
                                          const board::UpdateCardRequest* req,
                                          board::CardResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isMember(req->user_id(), req->board_id(), txn)) {
      res->set_error("Access denied: not a board member");
      return grpc::Status::OK;
    }

    const std::string priority =
        req->priority().empty() ? "medium" : req->priority();
    const int32_t assigneeId = req->assignee_id();

    pqxx::result rows;
    if (assigneeId > 0) {
      rows = txn.exec_params(
          "UPDATE BoardCards SET title = $1, description = $2, priority = $3, "
          "deadline = $4, assignee_id = $5 WHERE card_id = $6 AND board_id = "
          "$7 "
          "RETURNING card_id, column_id, board_id, title, description, "
          "priority, "
          "deadline, assignee_id, creator_id, position, created_at",
          req->title(), req->description(), priority,
          req->deadline() > 0 ? std::optional<int64_t>{req->deadline()} : std::nullopt, assigneeId,
          req->card_id(), req->board_id());
    } else {
      rows = txn.exec_params(
          "UPDATE BoardCards SET title = $1, description = $2, priority = $3, "
          "deadline = $4, assignee_id = NULL WHERE card_id = $5 AND board_id = "
          "$6 "
          "RETURNING card_id, column_id, board_id, title, description, "
          "priority, "
          "deadline, assignee_id, creator_id, position, created_at",
          req->title(), req->description(), priority,
          req->deadline() > 0 ? std::optional<int64_t>{req->deadline()} : std::nullopt, req->card_id(),
          req->board_id());
    }

    if (rows.empty()) {
      res->set_error("Card not found");
      return grpc::Status::OK;
    }

    this->logAction(req->board_id(), req->user_id(), "update_card", "card",
                    req->card_id(), "Updated card: " + req->title(), txn);

    txn.commit();
    this->fillCard(res->mutable_card(), rows[0]);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::MoveCard(grpc::ServerContext* /*ctx*/,
                                        const board::MoveCardRequest* req,
                                        board::CardResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isMember(req->user_id(), req->board_id(), txn)) {
      res->set_error("Access denied: not a board member");
      return grpc::Status::OK;
    }

    const auto rows = txn.exec_params(
        "UPDATE BoardCards SET column_id = $1, position = $2 "
        "WHERE card_id = $3 AND board_id = $4 "
        "RETURNING card_id, column_id, board_id, title, description, priority, "
        "deadline, assignee_id, creator_id, position, created_at",
        req->new_column_id(), req->new_position(), req->card_id(),
        req->board_id());

    if (rows.empty()) {
      res->set_error("Card not found");
      return grpc::Status::OK;
    }

    this->logAction(
        req->board_id(), req->user_id(), "move_card", "card", req->card_id(),
        "Moved card to column " + std::to_string(req->new_column_id()), txn);

    txn.commit();
    this->fillCard(res->mutable_card(), rows[0]);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::DeleteCard(grpc::ServerContext* /*ctx*/,
                                          const board::DeleteCardRequest* req,
                                          board::StatusResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isMember(req->user_id(), req->board_id(), txn)) {
      res->set_error("Access denied: not a board member");
      res->set_ok(false);
      return grpc::Status::OK;
    }

    this->logAction(req->board_id(), req->user_id(), "delete_card", "card",
                    req->card_id(), "", txn);

    txn.exec_params(
        "DELETE FROM BoardCards WHERE card_id = $1 AND board_id = $2",
        req->card_id(), req->board_id());

    txn.commit();
    res->set_ok(true);
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
    res->set_ok(false);
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::GetEmployees(grpc::ServerContext* /*ctx*/,
                                            const board::EmptyRequest* /*req*/,
                                            board::MemberList* res) {
  try {
    pqxx::work txn(*this->dbConnection);
    const auto rows = txn.exec(
        "SELECT employee_id, full_name FROM Employees "
        "WHERE status = 'работает' ORDER BY full_name");
    txn.commit();

    for (const auto& row : rows) {
      auto* m = res->add_members();
      m->set_employee_id(row["employee_id"].as<int32_t>());
      m->set_full_name(row["full_name"].as<std::string>());
    }
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

// ─────────────────────────────────────────────────────────────────────────────
// BoardServer
// ─────────────────────────────────────────────────────────────────────────────

std::tuple<BoardServerPtr, error> BoardServer::Create(
    const std::string& address, const std::string& dbConnectionString) {
  if (address.empty()) {
    return {nullptr, errors::New("gRPC address must not be empty")};
  }

  auto boardServer = std::shared_ptr<BoardServer>(new BoardServer());
  boardServer->serviceImpl = std::make_unique<BoardServiceImpl>(dbConnectionString);

  const auto initErr = boardServer->serviceImpl->Init();
  if (initErr) {
    return {nullptr, errors::Wrap(initErr, "BoardServiceImpl::Init failed")};
  }

  grpc::ServerBuilder builder;
  builder.AddListeningPort(address, grpc::InsecureServerCredentials());
  builder.RegisterService(boardServer->serviceImpl.get());
  boardServer->server = builder.BuildAndStart();

  if (!boardServer->server) {
    return {nullptr, errors::New("Failed to build gRPC board server")};
  }

  return {boardServer, nullptr};
}

void BoardServer::Wait() {
  if (this->server) {
    this->server->Wait();
  }
}

void BoardServer::Shutdown() {
  if (this->server) {
    this->server->Shutdown();
  }
}

// ── Free function
// ─────────────────────────────────────────────────────────────

error RunBoardServer(const std::string& address,
                     const std::string& dbConnectionString,
                     const std::atomic<bool>& shutdownFlag) {
  auto [boardServer, createErr] = BoardServer::Create(address, dbConnectionString);
  if (createErr) {
    return errors::Wrap(createErr, "RunBoardServer: failed to create server");
  }

  std::println("[INFO] Board gRPC server listening on {}", address);

  while (!shutdownFlag.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }

  boardServer->Shutdown();
  return nullptr;
}

}  // namespace boardSvc
