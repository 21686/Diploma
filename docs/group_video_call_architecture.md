# Архитектура групповых видеозвонков (Телемост)

## Текущее состояние (1:1 звонки)

Текущая реализация поддерживает только соединение двух участников через WebRTC Peer-to-Peer:

```
Участник A ──── WebRTC P2P ──── Участник B
               (сигналы через
               TeleMostService gRPC)
```

Сигнализация: Crow HTTP → RequestRouter → TeleMostService (gRPC, in-memory)

---

## Архитектура групповых звонков (Mesh)

### Схема

```
           ┌──── WebRTC P2P ────┐
           │                    │
Участник A ──── WebRTC P2P ──── Участник B
           │                    │
           └──── WebRTC P2P ────┘
                 Участник C
```

При N участниках каждый устанавливает N-1 Peer Connection. Подходит до 4–6 участников.

### Изменения в TeleMostServiceImpl

```cpp
struct Room {
    std::string room_id;
    int32_t creator_id{};
    std::vector<int32_t> participant_ids;  // уже есть
    int64_t created_at{};
};
```

При `JoinRoom`:
1. Добавить нового участника в `participant_ids`
2. Для каждого **существующего** участника поставить сигнал `peer-joined` с `from_user_id = new_user_id` в его очередь

При `CloseRoom` (участник покидает):
1. Удалить из `participant_ids`
2. Разослать `peer-left` всем оставшимся

### Изменения в TeleMostView.vue (фронтенд)

```
Вместо одного pc → Map<userId, RTCPeerConnection>
```

```js
const peerConnections = new Map()   // userId → RTCPeerConnection
const remoteStreams   = new Map()   // userId → MediaStream

async function handlePeerJoined(signal) {
  const peerId = signal.from_user_id
  const pc = createPeerConnectionFor(peerId)

  // Инициатор (тот, кто уже в комнате) создаёт offer
  const offer = await pc.createOffer()
  await pc.setLocalDescription(offer)
  sendSignal({ to_user_id: peerId, type: 'offer', payload: offer })
}
```

Каждый `RTCPeerConnection` рендерится в отдельный `<video>` элемент через `v-for`.

### Изменения в proto (telemost.proto)

Добавить в `RoomResponse`:
```proto
repeated int32 participant_ids = 5;
```

Добавить новый тип сигнала `peer-joined` и `peer-left` — передаются через существующий `SendSignal`.

### Изменения в схеме БД

Групповые звонки не требуют изменений в БД — состояние хранится in-memory в TeleMostServiceImpl.

Для персистентной истории звонков (опционально):
```sql
CREATE TABLE IF NOT EXISTS CallHistory (
    call_id     BIGSERIAL PRIMARY KEY,
    room_id     VARCHAR(64) NOT NULL,
    creator_id  INT NOT NULL REFERENCES Employees(employee_id),
    started_at  BIGINT NOT NULL,
    ended_at    BIGINT,
    participant_ids JSONB NOT NULL DEFAULT '[]'
);
```

### Масштабирование (SFU — для >6 участников)

При >6 участниках Mesh становится неэффективным. Нужен SFU (Selective Forwarding Unit):

```
Участник A ──┐
Участник B ──┤── SFU (mediasoup / Janus) ──┬── Участник A
Участник C ──┘                              ├── Участник B
                                             └── Участник C
```

Каждый участник публикует один поток → SFU → раздаёт всем остальным.

Интеграция: заменить TeleMostServiceImpl на адаптер к mediasoup (Node.js) или Janus (C).

### Порядок реализации

1. Обновить proto: добавить `participant_ids` в `RoomResponse`, добавить `peer-joined` / `peer-left` сигналы
2. Обновить TeleMostServiceImpl: рассылка `peer-joined` при JoinRoom
3. Обновить фронтенд: `peerConnections: Map`, динамическое создание PC при `peer-joined`
4. Обновить UI: grid layout для N видео
5. Обновить уведомление: `/api/v1/telemost/notify` принимает список `callee_ids[]`