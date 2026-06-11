<template>
  <div class="app-layout">
    <AppSidebar />

    <div class="telemost-content">
      <!-- Левая панель: список сотрудников -->
      <div class="tm-panel" :class="{ 'mobile-hidden': isMobile && !showPanel }">
        <div class="tm-panel-header">
          <h2>{{ t('telemost.title') }}</h2>
        </div>

        <div class="tm-search">
          <svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
               stroke-width="2" stroke-linecap="round">
            <circle cx="11" cy="11" r="8"/><line x1="21" y1="21" x2="16.65" y2="16.65"/>
          </svg>
          <input v-model="searchQuery" type="text" :placeholder="t('telemost.searchEmployee')" />
        </div>

        <div class="tm-section">
          <div class="tm-section-title">{{ t('telemost.employees') }}</div>

          <div v-if="loadingEmployees" class="tm-empty-small">{{ t('common.loading') }}</div>

          <div
            v-for="emp in filteredEmployees"
            :key="emp.id"
            class="tm-item"
            :class="{ active: isInCall(emp.id) }"
            @click="employeeClick(emp)"
          >
            <div class="tm-avatar" :style="{ background: avatarColor(emp.id) }">
              {{ initials(emp.full_name) }}
            </div>
            <div class="tm-item-info">
              <div class="tm-item-name">{{ emp.full_name }}</div>
              <div class="tm-item-sub">{{ emp.position || t('telemost.defaultPosition') }}</div>
            </div>
            <button
              class="tm-call-icon"
              :title="callState === 'idle'
                ? t('telemost.callTooltip', { name: emp.full_name })
                : t('telemost.inviteTooltip', { name: emp.full_name })"
              @click.stop="employeeClick(emp)"
            >
              <svg v-if="callState === 'idle'" width="14" height="14" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2" stroke-linecap="round">
                <path d="M23 7l-7 5 7 5V7z"/>
                <rect x="1" y="5" width="15" height="14" rx="2"/>
              </svg>
              <svg v-else width="14" height="14" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2.5" stroke-linecap="round">
                <line x1="12" y1="5" x2="12" y2="19"/>
                <line x1="5" y1="12" x2="19" y2="12"/>
              </svg>
            </button>
          </div>

          <div v-if="!loadingEmployees && filteredEmployees.length === 0" class="tm-empty-small">
            {{ searchQuery ? t('telemost.nothingFound') : t('telemost.noEmployees') }}
          </div>
        </div>

        <!-- Подключение по коду комнаты -->
        <div class="tm-join-panel">
          <div class="tm-section-title">{{ t('telemost.joinByCode') }}</div>
          <div class="tm-join-row">
            <input
              v-model="joinRoomId"
              type="text"
              class="tm-join-input"
              :placeholder="t('telemost.roomCode')"
              @keydown.enter="joinByRoomIdFromPanel"
            />
            <button
              class="tm-join-btn"
              :disabled="!joinRoomId.trim()"
              @click="joinByRoomIdFromPanel"
            >
              <svg width="16" height="16" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2.5" stroke-linecap="round">
                <polyline points="9 18 15 12 9 6"/>
              </svg>
            </button>
          </div>
        </div>
      </div>

      <!-- Основная область -->
      <div class="tm-main" :class="{ 'mobile-hidden': isMobile && showPanel }">
        <div class="tm-main-header">
          <button v-if="isMobile" class="tm-back-btn" @click="showPanel = true">
            <svg width="18" height="18" viewBox="0 0 24 24" fill="none"
                 stroke="currentColor" stroke-width="2.5" stroke-linecap="round">
              <polyline points="15 18 9 12 15 6"/>
            </svg>
          </button>
          <span class="tm-main-title">{{ callTitle }}</span>
          <div class="tm-conn-badge" :class="callState">
            <span class="tm-conn-dot"></span>
            {{ connLabel }}
          </div>
        </div>

        <!-- Пустое состояние -->
        <div v-if="callState === 'idle'" class="tm-monitor">
          <div class="tm-no-call">
            <div class="tm-monitor-icon">
              <svg width="48" height="48" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="1.5" stroke-linecap="round">
                <path d="M23 7l-7 5 7 5V7z"/>
                <rect x="1" y="5" width="15" height="14" rx="2"/>
              </svg>
            </div>
            <p class="tm-no-call-title">{{ t('telemost.noCalls') }}</p>
            <p class="tm-no-call-hint">{{ t('telemost.chooseEmployee') }}</p>

            <!-- Поле для входа по ссылке -->
            <div class="tm-join-box">
              <input
                v-model="joinRoomId"
                type="text"
                :placeholder="t('telemost.roomIdPlaceholder')"
                @keydown.enter="joinByRoomId"
              />
              <button class="tm-btn-accent" :disabled="!joinRoomId.trim()" @click="joinByRoomId">
                {{ t('telemost.join') }}
              </button>
            </div>
          </div>
        </div>

        <!-- Вызов / звонок -->
        <div v-else class="tm-call-view">
          <!-- Видеосетка участников -->
          <div class="tm-video-grid">
            <!-- Плитки удалённых участников -->
            <div
              v-for="peer in remotePeers"
              :key="peer.id"
              class="tm-tile"
            >
              <video
                :ref="setRemoteVideoRef(peer.id)"
                class="tm-tile-video"
                :class="{ 'has-stream': peer.hasStream }"
                autoplay
                playsinline
              ></video>
              <div v-if="!peer.hasStream" class="tm-tile-placeholder">
                <div class="tm-avatar-big" :style="{ background: avatarColor(peer.id) }">
                  {{ initials(peer.name) }}
                </div>
                <span>{{ t('telemost.connectingPeer') }}</span>
              </div>
              <div class="tm-video-label">{{ peer.name }}</div>
            </div>

            <!-- Плитка ожидания (никто ещё не подключился) -->
            <div v-if="remotePeers.length === 0" class="tm-tile">
              <div class="tm-tile-placeholder">
                <svg width="36" height="36" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="1.5" stroke-linecap="round">
                  <path d="M17 21v-2a4 4 0 0 0-4-4H5a4 4 0 0 0-4 4v2"/>
                  <circle cx="9" cy="7" r="4"/>
                  <path d="M23 21v-2a4 4 0 0 0-3-3.87"/>
                  <path d="M16 3.13a4 4 0 0 1 0 7.75"/>
                </svg>
                <span>{{ callState === 'calling' ? t('telemost.calling') : t('telemost.waitingOthers') }}</span>
              </div>
            </div>

            <!-- Плитка локального видео -->
            <div class="tm-tile tm-tile-local">
              <video
                ref="localVideoEl"
                class="tm-tile-video has-stream"
                autoplay
                playsinline
                muted
              ></video>
              <div v-if="camOff" class="tm-tile-placeholder">
                <svg width="24" height="24" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="2" stroke-linecap="round">
                  <line x1="1" y1="1" x2="23" y2="23"/>
                  <path d="M21 21H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h3m3-3h6l2 3h4a2 2 0 0 1 2 2v9.34"/>
                  <path d="M14.12 14.12A3 3 0 1 1 9.88 9.88"/>
                </svg>
              </div>
              <div class="tm-video-label">{{ t('telemost.you') }}</div>
            </div>
          </div>

          <!-- Статистика WebRTC -->
          <div class="tm-stats">
            <div class="tm-stat">
              <div class="tm-stat-label">{{ t('telemost.latency') }}</div>
              <div class="tm-stat-value">{{ stats.rtt !== null ? stats.rtt + ' ' + t('telemost.msUnit') : '—' }}</div>
            </div>
            <div class="tm-stat">
              <div class="tm-stat-label">{{ t('telemost.codec') }}</div>
              <div class="tm-stat-value">{{ stats.videoCodec || '—' }}</div>
            </div>
            <div class="tm-stat">
              <div class="tm-stat-label">{{ t('telemost.resolution') }}</div>
              <div class="tm-stat-value">{{ stats.resolution || '—' }}</div>
            </div>
            <div class="tm-stat">
              <div class="tm-stat-label">{{ t('telemost.participants') }}</div>
              <div class="tm-stat-value">{{ participantsCount }} / {{ MAX_PARTICIPANTS }}</div>
            </div>
            <div class="tm-stat">
              <div class="tm-stat-label">{{ t('telemost.room') }}</div>
              <div class="tm-stat-value room-id" :title="roomId">{{ roomId || '—' }}</div>
            </div>
          </div>

          <!-- Элементы управления -->
          <div class="tm-controls">
            <!-- Микрофон -->
            <button
              class="tm-ctrl-btn"
              :class="{ muted: micMuted }"
              :title="micMuted ? t('telemost.muteOn') : t('telemost.muteOff')"
              @click="toggleMic"
            >
              <svg v-if="!micMuted" width="20" height="20" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2" stroke-linecap="round">
                <path d="M12 1a3 3 0 0 0-3 3v8a3 3 0 0 0 6 0V4a3 3 0 0 0-3-3z"/>
                <path d="M19 10v2a7 7 0 0 1-14 0v-2"/>
                <line x1="12" y1="19" x2="12" y2="23"/>
                <line x1="8" y1="23" x2="16" y2="23"/>
              </svg>
              <svg v-else width="20" height="20" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2" stroke-linecap="round">
                <line x1="1" y1="1" x2="23" y2="23"/>
                <path d="M9 9v3a3 3 0 0 0 5.12 2.12"/>
                <path d="M15 9.34V4a3 3 0 0 0-5.94-.6"/>
                <path d="M17 16.95A7 7 0 0 1 5 12v-2m14 0v2"/>
                <line x1="12" y1="19" x2="12" y2="23"/>
                <line x1="8" y1="23" x2="16" y2="23"/>
              </svg>
            </button>

            <!-- Камера -->
            <button
              class="tm-ctrl-btn"
              :class="{ muted: camOff }"
              :title="camOff ? t('telemost.camOn') : t('telemost.camOff')"
              @click="toggleCam"
            >
              <svg v-if="!camOff" width="20" height="20" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2" stroke-linecap="round">
                <path d="M23 7l-7 5 7 5V7z"/>
                <rect x="1" y="5" width="15" height="14" rx="2"/>
              </svg>
              <svg v-else width="20" height="20" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2" stroke-linecap="round">
                <line x1="1" y1="1" x2="23" y2="23"/>
                <path d="M21 21H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h3m3-3h6l2 3h4a2 2 0 0 1 2 2v9.34"/>
                <path d="M14.12 14.12A3 3 0 1 1 9.88 9.88"/>
              </svg>
            </button>

            <!-- Завершить -->
            <button class="tm-ctrl-btn danger" :title="t('telemost.hangup')" @click="hangUp">
              <svg width="20" height="20" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2" stroke-linecap="round">
                <path d="M10.68 13.31a16 16 0 0 0 3.41 2.6l1.27-1.27a2 2 0 0 1 2.11-.45
                         12.84 12.84 0 0 0 2.81.7 2 2 0 0 1 1.72 2v3a2 2 0 0 1-2.18 2
                         19.79 19.79 0 0 1-8.63-3.07C9.44 17.25 7.76 15.59 6.06 13.37
                         a19.79 19.79 0 0 1-3.07-8.67A2 2 0 0 1 4.96 2.7h3a2 2 0 0 1 2 1.72
                         12.84 12.84 0 0 0 .7 2.81 2 2 0 0 1-.45 2.11L8.09 10.5"/>
                <line x1="23" y1="1" x2="1" y2="23"/>
              </svg>
            </button>

            <!-- Поделиться ID комнаты -->
            <button
              v-if="roomId"
              class="tm-ctrl-btn share"
              :title="t('telemost.copyRoomId')"
              @click="copyRoomId"
            >
              <svg width="18" height="18" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2" stroke-linecap="round">
                <rect x="9" y="9" width="13" height="13" rx="2"/>
                <path d="M5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1"/>
              </svg>
            </button>
          </div>

          <!-- Уведомление о копировании / приглашении -->
          <div v-if="copied" class="tm-copied-toast">{{ t('telemost.roomIdCopied') }}</div>
          <div v-if="inviteToast" class="tm-copied-toast">{{ inviteToast }}</div>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, computed, onMounted, onUnmounted, nextTick } from 'vue'
import { useRoute } from 'vue-router'
import { useI18n } from 'vue-i18n'
import { useSessionStore } from '../stores/session.js'
import { getApiBase, apiFetch } from '../api.js'
import AppSidebar from '../components/AppSidebar.vue'

const { t } = useI18n()
const route        = useRoute()
const session      = useSessionStore()
const myUserId     = computed(() => session.userId)

// ── UI state ──────────────────────────────────────────────────────────────────
const isMobile   = ref(window.innerWidth <= 768)
const showPanel  = ref(true)
const searchQuery = ref('')
const joinRoomId  = ref('')
const copied      = ref(false)

window.addEventListener('resize', () => { isMobile.value = window.innerWidth <= 768 })

// ── Employees ─────────────────────────────────────────────────────────────────
const employees        = ref([])
const loadingEmployees = ref(true)

const filteredEmployees = computed(() =>
  employees.value.filter(e =>
    e.id !== myUserId.value &&
    e.full_name.toLowerCase().includes(searchQuery.value.toLowerCase())
  )
)

async function loadEmployees() {
  try {
    const r = await apiFetch(`${getApiBase()}/boards/employees`)
    if (!r.ok) return
    const data = await r.json()
    employees.value = data.employees || data || []
  } catch (_) {
    // non-critical
  } finally {
    loadingEmployees.value = false
  }
}

// ── Call state ────────────────────────────────────────────────────────────────
const MAX_PARTICIPANTS = 8           // соответствует roomPolicy::MaxParticipants на сервере

const callState   = ref('idle')      // 'idle' | 'calling' | 'connected'
const roomId      = ref('')
const micMuted    = ref(false)
const camOff      = ref(false)
const inviteToast = ref('')

// Ростер удалённых участников — реактивный, рисует видеосетку
const remotePeers = ref([])          // [{ id, name, hasStream }]

const connLabel = computed(() => ({
  idle:      t('telemost.stateIdle'),
  calling:   t('telemost.stateCalling'),
  connected: t('telemost.stateConnected'),
}[callState.value]))

const participantsCount = computed(() => remotePeers.value.length + 1)

const callTitle = computed(() => {
  if (callState.value === 'idle') return t('telemost.connectionMonitor')
  if (remotePeers.value.length === 0) return t('telemost.defaultCallTitle')
  if (remotePeers.value.length === 1) return remotePeers.value[0].name
  return t('telemost.groupCallTitle', { count: participantsCount.value })
})

function isInCall(employeeId) {
  return callState.value !== 'idle' &&
         remotePeers.value.some(p => p.id === employeeId)
}

// ── WebRTC plumbing (нереактивное состояние, по одному соединению на пира) ───
const localVideoEl = ref(null)
const peerConnections = new Map()    // peerId -> RTCPeerConnection
const iceBuffers      = new Map()    // peerId -> [RTCIceCandidateInit] до setRemoteDescription
const remoteStreams   = new Map()    // peerId -> MediaStream
const videoEls        = new Map()    // peerId -> <video>

let localStream  = null
let filteredAudioTrack = null
let audioCtx     = null   // Web Audio API контекст для фильтрации
let muteGainNode = null   // GainNode для управления микрофоном
let pollTimer    = null

// Динамические ref'ы видеоэлементов: поток мог прийти раньше, чем плитка
function setRemoteVideoRef(peerId) {
  return (el) => {
    if (el) {
      videoEls.set(peerId, el)
      const stream = remoteStreams.get(peerId)
      if (stream && el.srcObject !== stream) el.srcObject = stream
    } else {
      videoEls.delete(peerId)
    }
  }
}

function peerName(peerId) {
  const emp = employees.value.find(e => e.id === peerId)
  return emp?.full_name || t('telemost.peer')
}

function addRosterEntry(peerId) {
  if (!remotePeers.value.some(p => p.id === peerId)) {
    remotePeers.value.push({ id: peerId, name: peerName(peerId), hasStream: false })
  }
}

function removePeer(peerId) {
  const pc = peerConnections.get(peerId)
  if (pc) pc.close()
  peerConnections.delete(peerId)
  iceBuffers.delete(peerId)
  remoteStreams.delete(peerId)
  videoEls.delete(peerId)
  remotePeers.value = remotePeers.value.filter(p => p.id !== peerId)
}

function buildIceConfig() {
  const host = window.location.hostname
  const isLocal = host === 'localhost' || host === '127.0.0.1'
  const servers = [
    { urls: 'stun:stun.l.google.com:19302' },
    { urls: 'stun:stun1.l.google.com:19302' },
  ]
  if (!isLocal) {
    servers.push({
      urls: [
        `turn:${host}:3478`,
        `turn:${host}:3478?transport=tcp`,
      ],
      username:   'pulse',
      credential: 'pulse2024',
    })
  }
  return { iceServers: servers }
}
const ICE_CONFIG = buildIceConfig()

// ── Stats ─────────────────────────────────────────────────────────────────────
const stats      = ref({ rtt: null, videoCodec: null, resolution: null })
let statsTimer   = null

async function updateStats() {
  if (peerConnections.size === 0) return
  // Агрегируем по всем соединениям: худший RTT, кодек/разрешение первого видеопотока
  let worstRtt = null
  let codec = null
  let resolution = null

  for (const pc of peerConnections.values()) {
    try {
      const reports = await pc.getStats()
      reports.forEach(report => {
        if (report.type === 'candidate-pair' && report.state === 'succeeded' &&
            report.currentRoundTripTime != null) {
          const rtt = Math.round(report.currentRoundTripTime * 1000)
          if (worstRtt === null || rtt > worstRtt) worstRtt = rtt
        }
        if (report.type === 'inbound-rtp' && report.kind === 'video') {
          if (!resolution && report.frameWidth && report.frameHeight) {
            resolution = `${report.frameWidth}×${report.frameHeight}`
          }
          if (!codec && report.codecId) {
            const c = reports.get(report.codecId)
            if (c) codec = c.mimeType?.replace('video/', '') || null
          }
        }
      })
    } catch (_) {}
  }

  stats.value = { rtt: worstRtt, videoCodec: codec, resolution }
}

// ── WebRTC core (mesh: отдельное соединение с каждым участником) ─────────────

function createPeerConnection(peerId) {
  const pc = new RTCPeerConnection(ICE_CONFIG)
  peerConnections.set(peerId, pc)
  iceBuffers.set(peerId, [])

  pc.onicecandidate = ({ candidate }) => {
    if (!candidate || !roomId.value) return
    sendSignal({
      room_id:      roomId.value,
      from_user_id: myUserId.value,
      to_user_id:   peerId,
      type:         'ice-candidate',
      payload:      JSON.stringify(candidate),
    })
  }

  pc.ontrack = ({ streams }) => {
    if (!streams || !streams[0]) return
    remoteStreams.set(peerId, streams[0])
    const el = videoEls.get(peerId)
    if (el && el.srcObject !== streams[0]) el.srcObject = streams[0]
    const peer = remotePeers.value.find(p => p.id === peerId)
    if (peer) peer.hasStream = true
    callState.value = 'connected'
  }

  pc.onconnectionstatechange = () => {
    // В группе отвал одного пира не завершает звонок — убираем только его плитку
    if (pc.connectionState === 'failed' || pc.connectionState === 'closed') {
      removePeer(peerId)
    }
  }

  addLocalTracksTo(pc)
  return pc
}

function addLocalTracksTo(pc) {
  if (!localStream) return
  localStream.getVideoTracks().forEach(t => pc.addTrack(t, localStream))
  if (filteredAudioTrack) {
    pc.addTrack(filteredAudioTrack, localStream)
  }
}

// Новичок инициирует соединение с каждым из уже подключившихся участников
async function offerToPeer(peerId) {
  addRosterEntry(peerId)
  const pc = peerConnections.get(peerId) || createPeerConnection(peerId)

  const offer = await pc.createOffer()
  await pc.setLocalDescription(offer)

  await sendSignal({
    room_id:      roomId.value,
    from_user_id: myUserId.value,
    to_user_id:   peerId,
    type:         'offer',
    payload:      JSON.stringify(pc.localDescription),
  })
}

async function flushIceBuffer(peerId, pc) {
  const buffered = iceBuffers.get(peerId) || []
  for (const c of buffered) {
    try { await pc.addIceCandidate(new RTCIceCandidate(c)) } catch (_) {}
  }
  iceBuffers.set(peerId, [])
}

// Полосный фильтр 800–8000 Гц + динамический компрессор.
// Возвращает отфильтрованный аудиотрек для передачи собеседнику.
function buildAudioFilterTrack(stream) {
  audioCtx     = new AudioContext()
  const source = audioCtx.createMediaStreamSource(stream)
  const dest   = audioCtx.createMediaStreamDestination()

  // Highpass 800 Гц — убирает гул, дыхание, низкочастотный фон
  const highpass       = audioCtx.createBiquadFilter()
  highpass.type        = 'highpass'
  highpass.frequency.value = 800
  highpass.Q.value     = 0.7

  // Lowpass 8000 Гц — убирает высокочастотное шипение и артефакты
  const lowpass        = audioCtx.createBiquadFilter()
  lowpass.type         = 'lowpass'
  lowpass.frequency.value = 8000
  lowpass.Q.value      = 0.7

  // Компрессор — выравнивает уровень громкости, убирает резкие пики
  const compressor             = audioCtx.createDynamicsCompressor()
  compressor.threshold.value   = -24
  compressor.knee.value        = 10
  compressor.ratio.value       = 4
  compressor.attack.value      = 0.003
  compressor.release.value     = 0.25

  // GainNode для управления mute без разрыва графа
  muteGainNode             = audioCtx.createGain()
  muteGainNode.gain.value  = 1.0

  source
    .connect(highpass)
    .connect(lowpass)
    .connect(compressor)
    .connect(muteGainNode)
    .connect(dest)

  return dest.stream.getAudioTracks()[0]
}

const audioConstraints = {
  echoCancellation: true,
  noiseSuppression: true,
  autoGainControl:  true,
}

async function getLocalMedia() {
  try {
    localStream = await navigator.mediaDevices.getUserMedia({ video: true, audio: audioConstraints })
  } catch (_) {
    // Fallback: audio only if camera unavailable
    try {
      localStream = await navigator.mediaDevices.getUserMedia({ video: false, audio: audioConstraints })
      camOff.value = true
    } catch (e) {
      throw new Error('Нет доступа к микрофону/камере: ' + e.message)
    }
  }

  // Локальный видеоэлемент — исходный поток (без обработки, без эха)
  if (localVideoEl.value) localVideoEl.value.srcObject = localStream

  // Отфильтрованный аудиотрек один на всех: добавляется в каждое соединение
  filteredAudioTrack = buildAudioFilterTrack(localStream)
}

// ── Caller flow ───────────────────────────────────────────────────────────────

function employeeClick(employee) {
  if (callState.value === 'idle') {
    initiateCall(employee)
  } else {
    inviteToCall(employee)
  }
}

async function initiateCall(employee) {
  if (callState.value !== 'idle') return
  if (isMobile.value) showPanel.value = false

  callState.value = 'calling'

  try {
    // 1. Create room
    const r = await apiFetch(`${getApiBase()}/telemost/rooms`, {
      method:  'POST',
      headers: { 'Content-Type': 'application/json' },
      body:    JSON.stringify({ user_id: myUserId.value }),
    })
    if (!r.ok) {
      throw new Error('Сервер Телемоста недоступен (код ' + r.status + '). Проверьте grpc_config.json на сервере.')
    }
    const room = await r.json()
    if (!room.room_id) {
      throw new Error('Не удалось получить ID комнаты от сервера')
    }
    roomId.value = room.room_id

    // 2. Setup local media; соединение создастся при offer от подключившегося
    await getLocalMedia()

    // 3. Notify callee via bell notification
    sendCallNotification(employee, roomId.value)

    // 4. Start polling for offers + ICE
    startPolling()
    statsTimer = setInterval(updateStats, 2000)

  } catch (e) {
    alert('Ошибка при вызове: ' + e.message)
    await hangUp()
  }
}

// Приглашение нового участника в уже идущий звонок
function inviteToCall(employee) {
  if (!roomId.value) return
  if (isInCall(employee.id)) return
  if (participantsCount.value >= MAX_PARTICIPANTS) {
    showInviteToast(t('telemost.roomFull', { max: MAX_PARTICIPANTS }))
    return
  }

  sendCallNotification(employee, roomId.value)
  showInviteToast(t('telemost.inviteSent', { name: employee.full_name }))
}

let inviteToastTimer = null
function showInviteToast(text) {
  inviteToast.value = text
  if (inviteToastTimer) clearTimeout(inviteToastTimer)
  inviteToastTimer = setTimeout(() => { inviteToast.value = '' }, 2500)
}

// ── Callee flow ───────────────────────────────────────────────────────────────

async function joinByRoomId() {
  const id = joinRoomId.value.trim()
  if (!id) return
  await joinRoom(id)
  joinRoomId.value = ''
}

async function joinByRoomIdFromPanel() {
  const id = joinRoomId.value.trim()
  if (!id) return
  if (isMobile.value) showPanel.value = false
  await joinRoom(id)
  joinRoomId.value = ''
}

async function joinRoom(id) {
  if (callState.value !== 'idle') return
  callState.value = 'calling'
  roomId.value    = id

  try {
    // 1. Join room on server
    const r = await apiFetch(`${getApiBase()}/telemost/rooms/join`, {
      method:  'POST',
      headers: { 'Content-Type': 'application/json' },
      body:    JSON.stringify({ room_id: id, user_id: myUserId.value }),
    })
    const room = await r.json()
    if (room.error) throw new Error(room.error)

    // 2. Setup local media
    await getLocalMedia()

    // 3. Mesh: новичок шлёт offer каждому уже подключившемуся участнику
    const others = (room.participant_ids || []).filter(pid => pid !== myUserId.value)
    for (const pid of others) {
      await offerToPeer(pid)
    }

    // 4. Start polling — answers, ICE и offers новых участников
    startPolling()
    statsTimer = setInterval(updateStats, 2000)

  } catch (e) {
    alert('Ошибка при подключении: ' + e.message)
    await hangUp()
  }
}

// ── Signal processing ─────────────────────────────────────────────────────────

function startPolling() {
  pollTimer = setInterval(pollSignals, 1000)
}

async function pollSignals() {
  if (!myUserId.value) return
  try {
    const r = await apiFetch(`${getApiBase()}/telemost/signals?user_id=${myUserId.value}`)
    if (!r.ok) return
    const data = await r.json()
    for (const sig of (data.signals || [])) {
      await handleSignal(sig)
    }
  } catch (_) {}
}

async function handleSignal(sig) {
  if (callState.value === 'idle') return
  if (sig.room_id && roomId.value && sig.room_id !== roomId.value) return

  const fromId = sig.from_user_id

  if (sig.type === 'offer') {
    // Подключился новый участник — он инициирует соединение с нами
    if (!roomId.value) roomId.value = sig.room_id
    addRosterEntry(fromId)
    const pc = peerConnections.get(fromId) || createPeerConnection(fromId)

    const offer = JSON.parse(sig.payload)
    await pc.setRemoteDescription(new RTCSessionDescription(offer))
    await flushIceBuffer(fromId, pc)

    const answer = await pc.createAnswer()
    await pc.setLocalDescription(answer)

    await sendSignal({
      room_id:      sig.room_id,
      from_user_id: myUserId.value,
      to_user_id:   fromId,
      type:         'answer',
      payload:      JSON.stringify(pc.localDescription),
    })

  } else if (sig.type === 'answer') {
    // Ответ участника на наш offer
    const pc = peerConnections.get(fromId)
    if (pc && pc.signalingState !== 'stable') {
      const answer = JSON.parse(sig.payload)
      await pc.setRemoteDescription(new RTCSessionDescription(answer))
      await flushIceBuffer(fromId, pc)
    }

  } else if (sig.type === 'ice-candidate') {
    try {
      const candidate = JSON.parse(sig.payload)
      if (candidate && candidate.candidate) {
        const pc = peerConnections.get(fromId)
        if (pc && pc.remoteDescription) {
          await pc.addIceCandidate(new RTCIceCandidate(candidate))
        } else {
          const buffer = iceBuffers.get(fromId) || []
          buffer.push(candidate)
          iceBuffers.set(fromId, buffer)
        }
      }
    } catch (_) {}

  } else if (sig.type === 'join') {
    // Участник вошёл в комнату: показываем плитку, offer придёт от него
    addRosterEntry(fromId)

  } else if (sig.type === 'leave') {
    // В группе выход одного участника не завершает звонок
    removePeer(fromId)
  }
}

// ── Signal helper ─────────────────────────────────────────────────────────────

async function sendSignal(payload) {
  try {
    await apiFetch(`${getApiBase()}/telemost/signal`, {
      method:  'POST',
      headers: { 'Content-Type': 'application/json' },
      body:    JSON.stringify(payload),
    })
  } catch (_) {}
}

// ── Call notification (bell) ──────────────────────────────────────────────────

async function sendCallNotification(employee, rId) {
  try {
    await apiFetch(`${getApiBase()}/telemost/notify`, {
      method:  'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({
        callee_id:   employee.id,
        caller_name: session.userName || 'Сотрудник',
        room_id:     rId,
      }),
    })
  } catch (_) {}
}

// ── Controls ──────────────────────────────────────────────────────────────────

function toggleMic() {
  if (!localStream) return
  micMuted.value = !micMuted.value
  if (muteGainNode) {
    muteGainNode.gain.value = micMuted.value ? 0 : 1
  } else {
    localStream.getAudioTracks().forEach(t => { t.enabled = !micMuted.value })
  }
}

function toggleCam() {
  if (!localStream) return
  localStream.getVideoTracks().forEach(t => { t.enabled = !t.enabled })
  camOff.value = !camOff.value
}

async function hangUp() {
  if (pollTimer)  { clearInterval(pollTimer);  pollTimer  = null }
  if (statsTimer) { clearInterval(statsTimer); statsTimer = null }

  if (roomId.value && myUserId.value) {
    try {
      await apiFetch(`${getApiBase()}/telemost/rooms?room_id=${roomId.value}&user_id=${myUserId.value}`, {
        method: 'DELETE',
      })
    } catch (_) {}
  }

  // Закрываем все соединения mesh-а
  for (const pc of peerConnections.values()) {
    pc.close()
  }
  peerConnections.clear()
  iceBuffers.clear()
  remoteStreams.clear()
  videoEls.clear()
  remotePeers.value = []

  if (audioCtx) { audioCtx.close(); audioCtx = null }
  muteGainNode = null
  filteredAudioTrack = null

  if (localStream) {
    localStream.getTracks().forEach(t => t.stop())
    localStream = null
  }

  if (localVideoEl.value) localVideoEl.value.srcObject = null

  callState.value   = 'idle'
  roomId.value      = ''
  micMuted.value    = false
  camOff.value      = false
  inviteToast.value = ''
  stats.value       = { rtt: null, videoCodec: null, resolution: null }
}

function copyRoomId() {
  if (!roomId.value) return
  navigator.clipboard.writeText(roomId.value).then(() => {
    copied.value = true
    setTimeout(() => { copied.value = false }, 2000)
  })
}

// ── Helpers ───────────────────────────────────────────────────────────────────

const COLORS = [
  '#6d28d9', '#059669', '#7c3aed', '#b45309',
  '#dc2626', '#8b5cf6', '#d97706', '#4f46e5',
]
function avatarColor(id) { return COLORS[(id || 0) % COLORS.length] }

function initials(name) {
  if (!name) return '?'
  return name.split(' ').slice(0, 2).map(w => w[0]).join('').toUpperCase()
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

onMounted(async () => {
  await loadEmployees()

  // Auto-join if opened with ?room=XXXX
  const qRoom = route.query.room
  if (qRoom) {
    await nextTick()
    await joinRoom(qRoom)
  }
})

onUnmounted(() => {
  hangUp()
})
</script>

<style scoped>
/* ── Layout ── */
.app-layout {
  height: 100vh;
  height: 100dvh;
  display: flex;
  overflow: hidden;
}
.telemost-content {
  flex: 1;
  display: flex;
  overflow: hidden;
}

/* ── Левая панель ── */
.tm-panel {
  width: 280px;
  min-width: 280px;
  display: flex;
  flex-direction: column;
  background: var(--surface);
  border-right: 1px solid var(--border);
  overflow: hidden;
}
.tm-panel-header {
  height: 60px;
  display: flex;
  align-items: center;
  padding: 0 20px;
  border-bottom: 1px solid var(--border);
  flex-shrink: 0;
}
.tm-panel-header h2 {
  font-size: 1rem;
  font-weight: 600;
  color: var(--text-muted);
}

/* ── Поиск ── */
.tm-search {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 10px 14px;
  border-bottom: 1px solid var(--border);
  flex-shrink: 0;
  color: var(--text-muted);
}
.tm-search input {
  flex: 1;
  border: none;
  background: transparent;
  color: var(--text);
  font-size: 0.875rem;
  outline: none;
}
.tm-search input::placeholder { color: var(--text-muted); }

/* ── Секции ── */
.tm-section {
  flex: 1;
  overflow-y: auto;
  padding: 12px 0 4px;
}
.tm-section-title {
  font-size: 0.72rem;
  font-weight: 700;
  color: var(--text-muted);
  text-transform: uppercase;
  letter-spacing: 0.06em;
  padding: 0 16px 6px;
}

/* ── Элемент списка ── */
.tm-item {
  display: flex;
  align-items: center;
  gap: 10px;
  padding: 8px 14px;
  cursor: pointer;
  border-radius: 8px;
  margin: 0 4px;
  transition: background var(--transition);
  position: relative;
}
.tm-item:hover { background: var(--surface-alt); }
.tm-item.active { background: var(--accent-glow); }

.tm-avatar {
  width: 36px; height: 36px;
  border-radius: 50%;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 0.8rem;
  font-weight: 700;
  color: white;
  flex-shrink: 0;
}

.tm-item-info { flex: 1; min-width: 0; }
.tm-item-name {
  font-size: 0.875rem;
  font-weight: 500;
  color: var(--text);
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.tm-item-sub {
  font-size: 0.75rem;
  color: var(--text-muted);
  margin-top: 1px;
}

.tm-call-icon {
  width: 26px; height: 26px;
  border: none;
  border-radius: 6px;
  background: transparent;
  color: var(--text-muted);
  display: flex;
  align-items: center;
  justify-content: center;
  cursor: pointer;
  opacity: 0;
  transition: opacity var(--transition), background var(--transition), color var(--transition);
  flex-shrink: 0;
}
.tm-item:hover .tm-call-icon { opacity: 1; }
.tm-call-icon:hover { background: var(--accent); color: white; }

.tm-empty-small {
  padding: 8px 16px;
  font-size: 0.8rem;
  color: var(--text-muted);
}

/* ── Основная область ── */
.tm-main {
  flex: 1;
  display: flex;
  flex-direction: column;
  overflow: hidden;
}
.tm-main-header {
  height: 60px;
  background: var(--surface);
  border-bottom: 1px solid var(--border);
  display: flex;
  align-items: center;
  padding: 0 20px;
  gap: 12px;
  flex-shrink: 0;
}
.tm-back-btn {
  width: 32px; height: 32px;
  border: none;
  border-radius: 8px;
  background: var(--surface-alt);
  color: var(--text-muted);
  display: flex;
  align-items: center;
  justify-content: center;
  cursor: pointer;
}
.tm-main-title {
  flex: 1;
  font-size: 0.95rem;
  font-weight: 600;
  color: var(--text);
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

/* Бейдж состояния */
.tm-conn-badge {
  display: flex;
  align-items: center;
  gap: 6px;
  font-size: 0.78rem;
  font-weight: 500;
  padding: 4px 10px;
  border-radius: 20px;
  flex-shrink: 0;
}
.tm-conn-badge.idle       { background: var(--surface-alt); color: var(--text-muted); }
.tm-conn-badge.calling    { background: rgba(245,158,11,.15); color: #f59e0b; }
.tm-conn-badge.connected  { background: rgba(34,197,94,.15);  color: #22c55e; }
.tm-conn-dot {
  width: 7px; height: 7px;
  border-radius: 50%;
  background: currentColor;
}

/* ── Пустое состояние ── */
.tm-monitor {
  flex: 1;
  display: flex;
  align-items: center;
  justify-content: center;
  background: var(--bg);
}
.tm-no-call {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 14px;
  text-align: center;
  padding: 40px;
}
.tm-monitor-icon {
  width: 80px; height: 80px;
  border-radius: 50%;
  background: var(--surface);
  border: 1.5px solid var(--border);
  display: flex;
  align-items: center;
  justify-content: center;
  color: var(--text-muted);
}
.tm-no-call-title { font-size: 1.05rem; font-weight: 600; color: var(--text); }
.tm-no-call-hint  {
  font-size: 0.875rem;
  color: var(--text-muted);
  max-width: 300px;
  line-height: 1.6;
}

.tm-join-box {
  display: flex;
  gap: 8px;
  margin-top: 8px;
  width: 100%;
  max-width: 320px;
}
.tm-join-box input {
  flex: 1;
  padding: 8px 12px;
  background: var(--surface-alt);
  border: 1.5px solid var(--border);
  border-radius: var(--radius-sm);
  color: var(--text);
  font-size: 0.875rem;
  outline: none;
}
.tm-join-box input:focus { border-color: var(--accent); }
.tm-btn-accent {
  padding: 8px 16px;
  border-radius: var(--radius-sm);
  border: none;
  background: var(--accent);
  color: white;
  font-size: 0.875rem;
  font-weight: 600;
  cursor: pointer;
  transition: background var(--transition);
  white-space: nowrap;
}
.tm-btn-accent:hover:not(:disabled) { background: var(--accent-hover); }
.tm-btn-accent:disabled { opacity: 0.4; cursor: default; }

/* ── Блок входа по коду в панели ── */
.tm-join-panel {
  margin-top: auto;
  padding: 14px 16px 16px;
  border-top: 1px solid var(--border);
}
.tm-join-row {
  display: flex;
  gap: 6px;
  margin-top: 8px;
}
.tm-join-input {
  flex: 1;
  padding: 9px 12px;
  background: var(--surface-alt);
  border: 1.5px solid var(--border);
  border-radius: var(--radius-sm);
  color: var(--text);
  font-size: 0.875rem;
  outline: none;
  min-width: 0;
  transition: border-color var(--transition);
}
.tm-join-input:focus { border-color: var(--accent); }
.tm-join-btn {
  flex-shrink: 0;
  width: 38px;
  height: 38px;
  display: flex;
  align-items: center;
  justify-content: center;
  border: none;
  border-radius: var(--radius-sm);
  background: var(--accent);
  color: #fff;
  cursor: pointer;
  transition: background var(--transition);
}
.tm-join-btn:hover:not(:disabled) { background: var(--accent-hover); }
.tm-join-btn:disabled { opacity: 0.4; cursor: default; }

/* ── Звонок ── */
.tm-call-view {
  flex: 1;
  display: flex;
  flex-direction: column;
  padding: 16px;
  gap: 12px;
  background: var(--bg);
  overflow: hidden;
}

/* Видеосетка: адаптивные плитки участников */
.tm-video-grid {
  flex: 1;
  display: grid;
  grid-template-columns: repeat(auto-fit, minmax(240px, 1fr));
  grid-auto-rows: 1fr;
  gap: 10px;
  background: #060d1a;
  border-radius: var(--radius);
  overflow: hidden;
  min-height: 0;
  padding: 10px;
}

/* Плитка участника */
.tm-tile {
  position: relative;
  background: #0f1928;
  border-radius: 8px;
  overflow: hidden;
  min-height: 140px;
}

.tm-tile-video {
  width: 100%;
  height: 100%;
  object-fit: cover;
  display: block;
  opacity: 0;
  transition: opacity 0.3s;
}
.tm-tile-video.has-stream { opacity: 1; }

/* Плейсхолдер плитки (нет видеопотока) */
.tm-tile-placeholder {
  position: absolute;
  inset: 0;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 12px;
  color: #64748b;
  font-size: 0.85rem;
}
.tm-avatar-big {
  width: 64px; height: 64px;
  border-radius: 50%;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 1.3rem;
  font-weight: 700;
  color: white;
}

/* Локальная плитка визуально отделена рамкой */
.tm-tile-local {
  border: 1.5px solid rgba(255,255,255,0.12);
}

/* Лейблы */
.tm-video-label {
  position: absolute;
  bottom: 8px;
  left: 10px;
  font-size: 0.72rem;
  color: rgba(255,255,255,0.6);
  background: rgba(0,0,0,0.35);
  padding: 2px 7px;
  border-radius: 4px;
  pointer-events: none;
}

/* ── Статистика ── */
.tm-stats {
  display: flex;
  gap: 10px;
  flex-shrink: 0;
}
.tm-stat {
  flex: 1;
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: 8px;
  padding: 8px 12px;
  text-align: center;
  min-width: 0;
}
.tm-stat-label {
  font-size: 0.68rem;
  color: var(--text-muted);
  text-transform: uppercase;
  letter-spacing: 0.04em;
  margin-bottom: 3px;
}
.tm-stat-value {
  font-size: 0.85rem;
  font-weight: 600;
  color: var(--text);
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.room-id { font-family: monospace; font-size: 0.78rem; }

/* ── Управление ── */
.tm-controls {
  display: flex;
  justify-content: center;
  gap: 12px;
  flex-shrink: 0;
}
.tm-ctrl-btn {
  width: 52px; height: 52px;
  border-radius: 50%;
  border: 1.5px solid var(--border);
  background: var(--surface);
  color: var(--text-muted);
  display: flex;
  align-items: center;
  justify-content: center;
  cursor: pointer;
  transition: background var(--transition), color var(--transition), border-color var(--transition);
}
.tm-ctrl-btn:hover {
  background: var(--surface-alt);
  color: var(--text);
  border-color: var(--accent);
}
.tm-ctrl-btn.muted {
  background: rgba(245,158,11,.12);
  border-color: rgba(245,158,11,.4);
  color: #f59e0b;
}
.tm-ctrl-btn.danger {
  background: rgba(220,38,38,.12);
  border-color: rgba(220,38,38,.4);
  color: var(--danger);
}
.tm-ctrl-btn.danger:hover {
  background: var(--danger);
  color: white;
  border-color: var(--danger);
}
.tm-ctrl-btn.share:hover {
  background: var(--accent);
  color: white;
  border-color: var(--accent);
}

/* Тост */
.tm-copied-toast {
  position: fixed;
  bottom: 28px;
  left: 50%;
  transform: translateX(-50%);
  background: var(--surface);
  border: 1px solid var(--border);
  color: var(--text);
  padding: 8px 18px;
  border-radius: 20px;
  font-size: 0.85rem;
  pointer-events: none;
  z-index: 999;
  box-shadow: 0 4px 16px rgba(0,0,0,0.3);
}

/* ── Мобайл ── */
@media (max-width: 768px) {
  .tm-panel {
    position: absolute;
    inset: 0;
    width: 100%;
    min-width: 0;
    z-index: 1;
  }
  .tm-main {
    position: absolute;
    inset: 0;
    width: 100%;
  }
  .telemost-content { position: relative; }
  .mobile-hidden { display: none !important; }
  .tm-panel-header { padding-left: 68px; }
  .tm-stats { gap: 6px; }
  .tm-stat  { padding: 6px 6px; }
  .tm-stat-label { font-size: 0.62rem; }
  .tm-stat-value { font-size: 0.78rem; }
  .tm-call-view  { padding: 10px; gap: 8px; }
  .tm-controls   { gap: 8px; }
  .tm-ctrl-btn   { width: 46px; height: 46px; }
}
</style>
