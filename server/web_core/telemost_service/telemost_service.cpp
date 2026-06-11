#include "telemost_service.hpp"

#include <iostream>

namespace teleMostSvc {

/// @brief Room policy constants for group calls (mesh topology)
namespace roomPolicy {
inline constexpr auto MaxParticipants = 8;
inline constexpr auto RoomIdLength = 12;
}  // namespace roomPolicy

// ─────────────────────────────────────────────────────────────────────────────
// TeleMostService (gRPC client)
// ─────────────────────────────────────────────────────────────────────────────

TeleMostService::TeleMostService(std::shared_ptr<grpc::Channel> channel)
    : stub(telemost::TeleMostService::NewStub(channel)) {}

std::tuple<TeleMostServicePtr, error> TeleMostService::Create(
    const std::string& grpcAddress) {
  if (grpcAddress.empty()) {
    return {nullptr, errors::New("gRPC address must not be empty")};
  }
  auto channel =
      grpc::CreateChannel(grpcAddress, grpc::InsecureChannelCredentials());
  return {std::make_shared<TeleMostService>(std::move(channel)), nullptr};
}

std::tuple<nlohmann::json, error> TeleMostService::CreateRoom(int32_t userId) {
  grpc::ClientContext ctx;
  telemost::CreateRoomRequest req;
  req.set_user_id(userId);

  telemost::RoomResponse res;
  const auto status = this->stub->CreateRoom(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  nlohmann::json participants = nlohmann::json::array();
  for (const auto id : res.participant_ids()) {
    participants.push_back(id);
  }
  return {nlohmann::json{{"room_id", res.room_id()},
                         {"participant_ids", participants}},
          nullptr};
}

std::tuple<nlohmann::json, error> TeleMostService::JoinRoom(
    const std::string& roomId, int32_t userId) {
  grpc::ClientContext ctx;
  telemost::JoinRoomRequest req;
  req.set_room_id(roomId);
  req.set_user_id(userId);

  telemost::RoomResponse res;
  const auto status = this->stub->JoinRoom(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  nlohmann::json participants = nlohmann::json::array();
  for (const auto id : res.participant_ids()) {
    participants.push_back(id);
  }
  return {nlohmann::json{{"room_id", res.room_id()},
                         {"participant_ids", participants}},
          nullptr};
}

error TeleMostService::SendSignal(const std::string& roomId, int32_t fromUserId,
                                  int32_t toUserId, const std::string& type,
                                  const std::string& payload) {
  grpc::ClientContext ctx;
  telemost::SendSignalRequest req;
  req.set_room_id(roomId);
  req.set_from_user_id(fromUserId);
  req.set_to_user_id(toUserId);
  req.set_type(type);
  req.set_payload(payload);

  telemost::StatusResponse res;
  const auto status = this->stub->SendSignal(&ctx, req, &res);
  if (!status.ok()) {
    return errors::New(status.error_message());
  }
  if (!res.ok()) {
    return errors::New(res.error());
  }
  return nullptr;
}

std::tuple<nlohmann::json, error> TeleMostService::GetSignals(int32_t userId) {
  grpc::ClientContext ctx;
  telemost::GetSignalsRequest req;
  req.set_user_id(userId);

  telemost::SignalList res;
  const auto status = this->stub->GetSignals(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  nlohmann::json signals = nlohmann::json::array();
  for (const auto& s : res.signals()) {
    signals.push_back({{"room_id", s.room_id()},
                       {"from_user_id", s.from_user_id()},
                       {"type", s.type()},
                       {"payload", s.payload()},
                       {"sent_at", s.sent_at()}});
  }
  return {signals, nullptr};
}

std::tuple<nlohmann::json, error> TeleMostService::GetRoom(
    const std::string& roomId) {
  grpc::ClientContext ctx;
  telemost::GetRoomRequest req;
  req.set_room_id(roomId);

  telemost::RoomResponse res;
  const auto status = this->stub->GetRoom(&ctx, req, &res);
  if (!status.ok()) {
    return {nlohmann::json{}, errors::New(status.error_message())};
  }
  if (!res.error().empty()) {
    return {nlohmann::json{}, errors::New(res.error())};
  }

  nlohmann::json participants = nlohmann::json::array();
  for (const auto id : res.participant_ids()) {
    participants.push_back(id);
  }
  return {nlohmann::json{{"room_id", res.room_id()},
                         {"participant_ids", participants}},
          nullptr};
}

error TeleMostService::CloseRoom(const std::string& roomId, int32_t userId) {
  grpc::ClientContext ctx;
  telemost::CloseRoomRequest req;
  req.set_room_id(roomId);
  req.set_user_id(userId);

  telemost::StatusResponse res;
  const auto status = this->stub->CloseRoom(&ctx, req, &res);
  if (!status.ok()) {
    return errors::New(status.error_message());
  }
  if (!res.ok()) {
    return errors::New(res.error());
  }
  return nullptr;
}

// ─────────────────────────────────────────────────────────────────────────────
// TeleMostServiceImpl (gRPC server — in-memory signaling)
// ─────────────────────────────────────────────────────────────────────────────

std::string TeleMostServiceImpl::generateRoomId() {
  static const char chars[] = "abcdefghijklmnopqrstuvwxyz0123456789";
  static thread_local std::mt19937 rng(std::random_device{}());
  std::uniform_int_distribution<> dist(0, sizeof(chars) - 2);
  std::string id;
  id.reserve(roomPolicy::RoomIdLength);
  for (int i = 0; i < roomPolicy::RoomIdLength; ++i) {
    id += chars[dist(rng)];
  }
  return id;
}

int64_t TeleMostServiceImpl::nowUnix() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

grpc::Status TeleMostServiceImpl::CreateRoom(
    grpc::ServerContext* /*ctx*/, const telemost::CreateRoomRequest* req,
    telemost::RoomResponse* res) {
  std::lock_guard<std::mutex> lock(this->mtx_);

  Room room;
  room.room_id = generateRoomId();
  room.creator_id = req->user_id();
  room.created_at = nowUnix();
  room.participant_ids.push_back(req->user_id());

  const std::string roomId = room.room_id;
  this->rooms_[roomId] = std::move(room);

  const auto& r = this->rooms_[roomId];
  res->set_room_id(r.room_id);
  for (const auto id : r.participant_ids) {
    res->add_participant_ids(id);
  }
  return grpc::Status::OK;
}

grpc::Status TeleMostServiceImpl::JoinRoom(grpc::ServerContext* /*ctx*/,
                                           const telemost::JoinRoomRequest* req,
                                           telemost::RoomResponse* res) {
  std::lock_guard<std::mutex> lock(this->mtx_);

  auto it = this->rooms_.find(req->room_id());
  if (it == this->rooms_.end()) {
    res->set_error("Room not found");
    return grpc::Status::OK;
  }

  Room& room = it->second;

  // Add user if not already a participant
  const bool already =
      std::any_of(room.participant_ids.begin(), room.participant_ids.end(),
                  [&](int32_t id) { return id == req->user_id(); });
  if (!already) {
    // Reject join when the room is full (mesh topology limit)
    if (room.participant_ids.size() >=
        static_cast<std::size_t>(roomPolicy::MaxParticipants)) {
      res->set_error("Room is full");
      return grpc::Status::OK;
    }

    // Broadcast "join" signal so existing peers learn about the newcomer
    PendingSignal joinSig;
    joinSig.room_id = req->room_id();
    joinSig.from_user_id = req->user_id();
    joinSig.type = "join";
    joinSig.payload = "{}";
    joinSig.sent_at = nowUnix();

    for (const auto id : room.participant_ids) {
      this->signalQueues_[id].push_back(joinSig);
    }

    room.participant_ids.push_back(req->user_id());
  }

  res->set_room_id(room.room_id);
  for (const auto id : room.participant_ids) {
    res->add_participant_ids(id);
  }
  return grpc::Status::OK;
}

grpc::Status TeleMostServiceImpl::SendSignal(
    grpc::ServerContext* /*ctx*/, const telemost::SendSignalRequest* req,
    telemost::StatusResponse* res) {
  std::lock_guard<std::mutex> lock(this->mtx_);

  auto it = this->rooms_.find(req->room_id());
  if (it == this->rooms_.end()) {
    res->set_error("Room not found");
    res->set_ok(false);
    return grpc::Status::OK;
  }

  const Room& room = it->second;

  PendingSignal sig;
  sig.room_id = req->room_id();
  sig.from_user_id = req->from_user_id();
  sig.type = req->type();
  sig.payload = req->payload();
  sig.sent_at = nowUnix();

  if (req->to_user_id() != 0) {
    // Unicast
    this->signalQueues_[req->to_user_id()].push_back(sig);
  } else {
    // Broadcast to all peers except sender
    for (const auto id : room.participant_ids) {
      if (id != req->from_user_id()) {
        this->signalQueues_[id].push_back(sig);
      }
    }
  }

  res->set_ok(true);
  return grpc::Status::OK;
}

grpc::Status TeleMostServiceImpl::GetSignals(
    grpc::ServerContext* /*ctx*/, const telemost::GetSignalsRequest* req,
    telemost::SignalList* res) {
  std::lock_guard<std::mutex> lock(this->mtx_);

  auto it = this->signalQueues_.find(req->user_id());
  if (it == this->signalQueues_.end()) {
    return grpc::Status::OK;
  }

  for (const auto& s : it->second) {
    auto* sig = res->add_signals();
    sig->set_room_id(s.room_id);
    sig->set_from_user_id(s.from_user_id);
    sig->set_type(s.type);
    sig->set_payload(s.payload);
    sig->set_sent_at(s.sent_at);
  }

  // Clear the queue after delivery
  it->second.clear();
  return grpc::Status::OK;
}

grpc::Status TeleMostServiceImpl::GetRoom(grpc::ServerContext* /*ctx*/,
                                          const telemost::GetRoomRequest* req,
                                          telemost::RoomResponse* res) {
  std::lock_guard<std::mutex> lock(this->mtx_);

  auto it = this->rooms_.find(req->room_id());
  if (it == this->rooms_.end()) {
    res->set_error("Room not found");
    return grpc::Status::OK;
  }

  const Room& room = it->second;
  res->set_room_id(room.room_id);
  for (const auto id : room.participant_ids) {
    res->add_participant_ids(id);
  }
  return grpc::Status::OK;
}

grpc::Status TeleMostServiceImpl::CloseRoom(
    grpc::ServerContext* /*ctx*/, const telemost::CloseRoomRequest* req,
    telemost::StatusResponse* res) {
  std::lock_guard<std::mutex> lock(this->mtx_);

  auto it = this->rooms_.find(req->room_id());
  if (it == this->rooms_.end()) {
    res->set_error("Room not found");
    res->set_ok(false);
    return grpc::Status::OK;
  }

  Room& room = it->second;

  // Remove user from participant list
  room.participant_ids.erase(
      std::remove(room.participant_ids.begin(), room.participant_ids.end(),
                  req->user_id()),
      room.participant_ids.end());

  // Broadcast "leave" signal to remaining participants
  PendingSignal leaveSig;
  leaveSig.room_id = req->room_id();
  leaveSig.from_user_id = req->user_id();
  leaveSig.type = "leave";
  leaveSig.payload = "{}";
  leaveSig.sent_at = nowUnix();

  for (const auto id : room.participant_ids) {
    this->signalQueues_[id].push_back(leaveSig);
  }

  // Remove room if no participants remain
  if (room.participant_ids.empty()) {
    this->rooms_.erase(it);
  }

  res->set_ok(true);
  return grpc::Status::OK;
}

// ─────────────────────────────────────────────────────────────────────────────
// TeleMostServer
// ─────────────────────────────────────────────────────────────────────────────

std::tuple<TeleMostServerPtr, error> TeleMostServer::Create(
    const std::string& address) {
  if (address.empty()) {
    return {nullptr, errors::New("gRPC address must not be empty")};
  }

  auto srv = std::shared_ptr<TeleMostServer>(new TeleMostServer());
  srv->serviceImpl_ = std::make_unique<TeleMostServiceImpl>();

  grpc::ServerBuilder builder;
  builder.AddListeningPort(address, grpc::InsecureServerCredentials());
  builder.RegisterService(srv->serviceImpl_.get());
  srv->server_ = builder.BuildAndStart();

  if (!srv->server_) {
    return {nullptr, errors::New("Failed to build gRPC telemost server")};
  }

  return {srv, nullptr};
}

void TeleMostServer::Wait() {
  if (this->server_) {
    this->server_->Wait();
  }
}

void TeleMostServer::Shutdown() {
  if (this->server_) {
    this->server_->Shutdown();
  }
}

error RunTeleMostServer(const std::string& address,
                        const std::atomic<bool>& shutdownFlag) {
  auto [server, createErr] = TeleMostServer::Create(address);
  if (createErr) {
    return errors::Wrap(createErr,
                        "RunTeleMostServer: failed to create server");
  }

  std::cout << "[INFO] TeleMost gRPC server listening on " << address << "\n";

  while (!shutdownFlag.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }

  server->Shutdown();
  return nullptr;
}

}  // namespace teleMostSvc
