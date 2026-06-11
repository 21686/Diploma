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
    members.push_back({{"employee_id", m.employee_id()}, {"full_name", m.full_name()}});
  }
  return {members, nullptr};
}

// ── Checklist & comment client wrappers
// ──────────────────────────────────────────

namespace {

nlohmann::json checklistItemToJson(const board::ChecklistItem& item) {
  return nlohmann::json{{"item_id", item.item_id()},
                        {"checklist_id", item.checklist_id()},
                        {"text", item.text()},
                        {"is_done", item.is_done()},
                        {"position", item.position()},
                        {"created_at", item.created_at()}};
}

nlohmann::json commentToJson(const board::CardComment& comment) {
  return nlohmann::json{{"comment_id", comment.comment_id()},
                        {"card_id", comment.card_id()},
                        {"author_id", comment.author_id()},
                        {"author_name", comment.author_name()},
                        {"text", comment.text()},
                        {"created_at", comment.created_at()},
                        {"edited_at", comment.edited_at()}};
}

}  // namespace

std::tuple<nlohmann::json, error> BoardService::GetCardDetails(int64_t cardId,
                                                               int64_t boardId,
                                                               int32_t userId) {
  grpc::ClientContext ctx;
  board::GetCardDetailsRequest req;
  req.set_card_id(cardId);
  req.set_board_id(boardId);
  req.set_user_id(userId);

  board::CardDetailsResponse res;
  const auto status = this->stub->GetCardDetails(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  nlohmann::json items = nlohmann::json::array();
  for (const auto& item : res.checklist().items()) {
    items.push_back(checklistItemToJson(item));
  }
  nlohmann::json comments = nlohmann::json::array();
  for (const auto& comment : res.comments()) {
    comments.push_back(commentToJson(comment));
  }
  return {nlohmann::json{{"checklist",
                          {{"checklist_id", res.checklist().checklist_id()},
                           {"card_id", res.checklist().card_id()},
                           {"items", items}}},
                         {"comments", comments}},
          nullptr};
}

std::tuple<nlohmann::json, error> BoardService::AddChecklistItem(
    int64_t cardId, int64_t boardId, const std::string& text, int32_t userId) {
  grpc::ClientContext ctx;
  board::AddChecklistItemRequest req;
  req.set_card_id(cardId);
  req.set_board_id(boardId);
  req.set_text(text);
  req.set_user_id(userId);

  board::ChecklistItemResponse res;
  const auto status = this->stub->AddChecklistItem(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }
  return {checklistItemToJson(res.item()), nullptr};
}

std::tuple<nlohmann::json, error> BoardService::UpdateChecklistItem(
    int64_t itemId, int64_t cardId, int64_t boardId, const std::string& text,
    bool isDone, int32_t userId) {
  grpc::ClientContext ctx;
  board::UpdateChecklistItemRequest req;
  req.set_item_id(itemId);
  req.set_card_id(cardId);
  req.set_board_id(boardId);
  req.set_text(text);
  req.set_is_done(isDone);
  req.set_user_id(userId);

  board::ChecklistItemResponse res;
  const auto status = this->stub->UpdateChecklistItem(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }
  return {checklistItemToJson(res.item()), nullptr};
}

error BoardService::DeleteChecklistItem(int64_t itemId, int64_t cardId,
                                        int64_t boardId, int32_t userId) {
  grpc::ClientContext ctx;
  board::DeleteChecklistItemRequest req;
  req.set_item_id(itemId);
  req.set_card_id(cardId);
  req.set_board_id(boardId);
  req.set_user_id(userId);

  board::StatusResponse res;
  const auto status = this->stub->DeleteChecklistItem(&ctx, req, &res);
  if (!status.ok()) {
    return errors::New(status.error_message());
  }
  if (!res.ok()) {
    return errors::New(res.error());
  }
  return nullptr;
}

std::tuple<nlohmann::json, error> BoardService::AddComment(
    int64_t cardId, int64_t boardId, const std::string& text, int32_t userId) {
  grpc::ClientContext ctx;
  board::AddCommentRequest req;
  req.set_card_id(cardId);
  req.set_board_id(boardId);
  req.set_text(text);
  req.set_user_id(userId);

  board::CommentResponse res;
  const auto status = this->stub->AddComment(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }
  return {commentToJson(res.comment()), nullptr};
}

std::tuple<nlohmann::json, error> BoardService::UpdateComment(
    int64_t commentId, int64_t cardId, int64_t boardId,
    const std::string& text, int32_t userId) {
  grpc::ClientContext ctx;
  board::UpdateCommentRequest req;
  req.set_comment_id(commentId);
  req.set_card_id(cardId);
  req.set_board_id(boardId);
  req.set_text(text);
  req.set_user_id(userId);

  board::CommentResponse res;
  const auto status = this->stub->UpdateComment(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }
  return {commentToJson(res.comment()), nullptr};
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

// ── Checklist & Comment helpers
// ──────────────────────────────────────────────

void BoardServiceImpl::fillChecklistItem(board::ChecklistItem* info,
                                         const pqxx::row& row) {
  info->set_item_id(row["item_id"].as<int64_t>());
  info->set_checklist_id(row["checklist_id"].as<int64_t>());
  info->set_text(row["text"].as<std::string>());
  info->set_is_done(row["is_done"].as<bool>());
  info->set_position(row["position"].as<int32_t>());
  info->set_created_at(row["created_at"].as<int64_t>());
}

void BoardServiceImpl::fillComment(board::CardComment* info,
                                   const pqxx::row& row) {
  info->set_comment_id(row["comment_id"].as<int64_t>());
  info->set_card_id(row["card_id"].as<int64_t>());
  info->set_author_id(row["author_id"].as<int32_t>());
  info->set_author_name(row["author_name"].is_null()
                            ? ""
                            : row["author_name"].as<std::string>());
  info->set_text(row["text"].as<std::string>());
  info->set_created_at(row["created_at"].as<int64_t>());
  info->set_edited_at(row["edited_at"].is_null()
                          ? 0
                          : row["edited_at"].as<int64_t>());
}

int64_t BoardServiceImpl::ensureChecklist(int64_t cardId, int64_t boardId,
                                          pqxx::work& txn) {
  const auto existing = txn.exec_params(
      "SELECT checklist_id FROM BoardCardChecklists WHERE card_id = $1",
      cardId);
  if (!existing.empty()) {
    return existing[0]["checklist_id"].as<int64_t>();
  }

  const auto inserted = txn.exec_params(
      "INSERT INTO BoardCardChecklists (card_id, board_id, created_at) "
      "VALUES ($1, $2, $3) RETURNING checklist_id",
      cardId, boardId, nowUnix());
  return inserted[0]["checklist_id"].as<int64_t>();
}

// ── Checklist & Comment RPCs
// ─────────────────────────────────────────────────

grpc::Status BoardServiceImpl::GetCardDetails(
    grpc::ServerContext* /*ctx*/, const board::GetCardDetailsRequest* req,
    board::CardDetailsResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isMember(req->user_id(), req->board_id(), txn)) {
      res->set_error("Access denied");
      return grpc::Status::OK;
    }

    auto* checklist = res->mutable_checklist();
    checklist->set_card_id(req->card_id());

    const auto listRows = txn.exec_params(
        "SELECT checklist_id FROM BoardCardChecklists WHERE card_id = $1",
        req->card_id());
    if (!listRows.empty()) {
      const auto checklistId = listRows[0]["checklist_id"].as<int64_t>();
      checklist->set_checklist_id(checklistId);

      const auto itemRows = txn.exec_params(
          "SELECT item_id, checklist_id, text, is_done, position, created_at "
          "FROM BoardCardChecklistItems "
          "WHERE checklist_id = $1 ORDER BY position, item_id",
          checklistId);
      for (const auto& row : itemRows) {
        this->fillChecklistItem(checklist->add_items(), row);
      }
    }

    const auto commentRows = txn.exec_params(
        "SELECT c.comment_id, c.card_id, c.author_id, e.full_name AS "
        "author_name, c.text, c.created_at, c.edited_at "
        "FROM BoardCardComments c "
        "LEFT JOIN Employees e ON e.employee_id = c.author_id "
        "WHERE c.card_id = $1 ORDER BY c.created_at",
        req->card_id());
    for (const auto& row : commentRows) {
      this->fillComment(res->add_comments(), row);
    }

    txn.commit();
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::AddChecklistItem(
    grpc::ServerContext* /*ctx*/, const board::AddChecklistItemRequest* req,
    board::ChecklistItemResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isMember(req->user_id(), req->board_id(), txn)) {
      res->set_error("Access denied");
      return grpc::Status::OK;
    }

    if (req->text().empty()) {
      res->set_error("Item text must not be empty");
      return grpc::Status::OK;
    }

    const auto checklistId =
        this->ensureChecklist(req->card_id(), req->board_id(), txn);

    const auto positionRow = txn.exec_params(
        "SELECT COALESCE(MAX(position), -1) + 1 AS next_pos "
        "FROM BoardCardChecklistItems WHERE checklist_id = $1",
        checklistId);
    const auto position = positionRow[0]["next_pos"].as<int32_t>();

    const auto inserted = txn.exec_params(
        "INSERT INTO BoardCardChecklistItems "
        "(checklist_id, text, is_done, position, created_at) "
        "VALUES ($1, $2, FALSE, $3, $4) "
        "RETURNING item_id, checklist_id, text, is_done, position, created_at",
        checklistId, req->text(), position, nowUnix());

    this->fillChecklistItem(res->mutable_item(), inserted[0]);
    this->logAction(req->board_id(), req->user_id(), "add_checklist_item",
                    "card", req->card_id(), req->text(), txn);
    txn.commit();
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::UpdateChecklistItem(
    grpc::ServerContext* /*ctx*/, const board::UpdateChecklistItemRequest* req,
    board::ChecklistItemResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isMember(req->user_id(), req->board_id(), txn)) {
      res->set_error("Access denied");
      return grpc::Status::OK;
    }

    const auto updated = txn.exec_params(
        "UPDATE BoardCardChecklistItems SET text = $1, is_done = $2 "
        "WHERE item_id = $3 "
        "RETURNING item_id, checklist_id, text, is_done, position, created_at",
        req->text(), req->is_done(), req->item_id());
    if (updated.empty()) {
      res->set_error("Checklist item not found");
      return grpc::Status::OK;
    }

    this->fillChecklistItem(res->mutable_item(), updated[0]);
    this->logAction(req->board_id(), req->user_id(), "update_checklist_item",
                    "card", req->card_id(), req->text(), txn);
    txn.commit();
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::DeleteChecklistItem(
    grpc::ServerContext* /*ctx*/, const board::DeleteChecklistItemRequest* req,
    board::StatusResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isMember(req->user_id(), req->board_id(), txn)) {
      res->set_ok(false);
      res->set_error("Access denied");
      return grpc::Status::OK;
    }

    const auto deleted = txn.exec_params(
        "DELETE FROM BoardCardChecklistItems WHERE item_id = $1 "
        "RETURNING item_id",
        req->item_id());
    if (deleted.empty()) {
      res->set_ok(false);
      res->set_error("Checklist item not found");
      return grpc::Status::OK;
    }

    this->logAction(req->board_id(), req->user_id(), "delete_checklist_item",
                    "card", req->card_id(),
                    "item " + std::to_string(req->item_id()), txn);
    txn.commit();
    res->set_ok(true);
  } catch (const std::exception& ex) {
    res->set_ok(false);
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::AddComment(grpc::ServerContext* /*ctx*/,
                                          const board::AddCommentRequest* req,
                                          board::CommentResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isMember(req->user_id(), req->board_id(), txn)) {
      res->set_error("Access denied");
      return grpc::Status::OK;
    }

    if (req->text().empty()) {
      res->set_error("Comment text must not be empty");
      return grpc::Status::OK;
    }

    const auto inserted = txn.exec_params(
        "INSERT INTO BoardCardComments "
        "(card_id, board_id, author_id, text, created_at) "
        "VALUES ($1, $2, $3, $4, $5) "
        "RETURNING comment_id, card_id, author_id, text, created_at, edited_at",
        req->card_id(), req->board_id(), req->user_id(), req->text(),
        nowUnix());

    const auto authorRow = txn.exec_params(
        "SELECT full_name FROM Employees WHERE employee_id = $1",
        req->user_id());

    auto* comment = res->mutable_comment();
    comment->set_comment_id(inserted[0]["comment_id"].as<int64_t>());
    comment->set_card_id(inserted[0]["card_id"].as<int64_t>());
    comment->set_author_id(inserted[0]["author_id"].as<int32_t>());
    comment->set_author_name(
        authorRow.empty() ? "" : authorRow[0]["full_name"].as<std::string>());
    comment->set_text(inserted[0]["text"].as<std::string>());
    comment->set_created_at(inserted[0]["created_at"].as<int64_t>());
    comment->set_edited_at(0);

    this->logAction(req->board_id(), req->user_id(), "add_comment", "card",
                    req->card_id(), req->text(), txn);
    txn.commit();
  } catch (const std::exception& ex) {
    res->set_error(ex.what());
  }
  return grpc::Status::OK;
}

grpc::Status BoardServiceImpl::UpdateComment(
    grpc::ServerContext* /*ctx*/, const board::UpdateCommentRequest* req,
    board::CommentResponse* res) {
  try {
    pqxx::work txn(*this->dbConnection);

    if (!this->isMember(req->user_id(), req->board_id(), txn)) {
      res->set_error("Access denied");
      return grpc::Status::OK;
    }

    const auto ownerRows = txn.exec_params(
        "SELECT author_id FROM BoardCardComments WHERE comment_id = $1",
        req->comment_id());
    if (ownerRows.empty()) {
      res->set_error("Comment not found");
      return grpc::Status::OK;
    }
    if (ownerRows[0]["author_id"].as<int32_t>() != req->user_id()) {
      res->set_error("Only the author can edit the comment");
      return grpc::Status::OK;
    }

    const auto updated = txn.exec_params(
        "UPDATE BoardCardComments SET text = $1, edited_at = $2 "
        "WHERE comment_id = $3 "
        "RETURNING comment_id, card_id, author_id, text, created_at, edited_at",
        req->text(), nowUnix(), req->comment_id());

    const auto authorRow = txn.exec_params(
        "SELECT full_name FROM Employees WHERE employee_id = $1",
        req->user_id());

    auto* comment = res->mutable_comment();
    comment->set_comment_id(updated[0]["comment_id"].as<int64_t>());
    comment->set_card_id(updated[0]["card_id"].as<int64_t>());
    comment->set_author_id(updated[0]["author_id"].as<int32_t>());
    comment->set_author_name(
        authorRow.empty() ? "" : authorRow[0]["full_name"].as<std::string>());
    comment->set_text(updated[0]["text"].as<std::string>());
    comment->set_created_at(updated[0]["created_at"].as<int64_t>());
    comment->set_edited_at(updated[0]["edited_at"].is_null()
                                ? 0
                                : updated[0]["edited_at"].as<int64_t>());

    this->logAction(req->board_id(), req->user_id(), "update_comment", "card",
                    req->card_id(), req->text(), txn);
    txn.commit();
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
