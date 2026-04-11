<template>
  <div class="app-layout">
    <AppSidebar />

    <!-- Панель чатов -->
    <div class="chat-list-panel" :class="{ 'mobile-hidden': isMobile && !showChatList }">
      <div class="chat-list-header">
        <h2>Чаты</h2>
        <button class="new-chat-btn" title="Создать чат" @click="openNewChatModal">
          <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round">
            <line x1="12" y1="5" x2="12" y2="19"/><line x1="5" y1="12" x2="19" y2="12"/>
          </svg>
        </button>
      </div>
      <div class="chat-search">
        <input v-model="searchQuery" type="text" placeholder="Поиск по чатам..." />
      </div>
      <div class="chat-list">
        <div v-if="loadingChats" class="chat-list-loading">Загрузка...</div>
        <div
          v-for="chat in filteredChats"
          :key="chat.id"
          class="chat-item"
          :class="{ active: currentChatId === chat.id }"
          @click="selectChat(chat)"
        >
          <div class="chat-avatar">{{ chat.initials }}</div>
          <div class="chat-info">
            <div class="chat-name">{{ chat.name }}</div>
            <div class="chat-preview">{{ chatPreviews[chat.id] || '...' }}</div>
          </div>
        </div>
      </div>
    </div>

    <!-- Модальное окно: создать чат -->
    <div v-if="newChatModal.show" class="modal-backdrop" @click.self="closeNewChatModal">
      <div class="modal-card">
        <h3>Новый чат</h3>
        <div class="modal-field">
          <label>Название чата</label>
          <input v-model="newChatModal.name" type="text" placeholder="Введите название..." @keyup.enter="submitNewChat" />
        </div>
        <div class="modal-field">
          <label>Участники</label>
          <input v-model="newChatModal.search" type="text" placeholder="Поиск сотрудников..." />
          <div class="emp-list">
            <label
              v-for="emp in filteredModalEmployees"
              :key="emp.id"
              class="emp-check-row"
            >
              <input type="checkbox" :value="emp.id" v-model="newChatModal.selectedIds" />
              <span>{{ emp.full_name }}</span>
              <span class="emp-pos">{{ emp.position }}</span>
            </label>
            <div v-if="filteredModalEmployees.length === 0" class="emp-empty">Нет сотрудников</div>
          </div>
        </div>
        <div v-if="newChatModal.error" class="modal-error">{{ newChatModal.error }}</div>
        <div class="modal-actions">
          <button class="btn-cancel" @click="closeNewChatModal">Отмена</button>
          <button class="btn-create" :disabled="newChatModal.loading" @click="submitNewChat">
            {{ newChatModal.loading ? 'Создание...' : 'Создать' }}
          </button>
        </div>
      </div>
    </div>

    <!-- Область чата -->
    <div class="chat-area" :class="{ 'mobile-hidden': isMobile && showChatList }">
      <!-- Шапка чата -->
      <div class="chat-header">
        <div class="chat-header-left">
          <button v-if="isMobile" class="back-to-chats-btn" @click="showChatList = true" aria-label="К списку чатов">
            <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round">
              <polyline points="15 18 9 12 15 6"/>
            </svg>
          </button>
          <div class="chat-header-avatar">{{ currentChat?.initials || 'ОЧ' }}</div>
          <span class="chat-title">{{ currentChat?.name || 'Общий чат' }}</span>
        </div>
        <div class="chat-header-right">
          <router-link to="/profile" class="profile-btn" title="Профиль">👤</router-link>
        </div>
      </div>

      <!-- Сообщения -->
      <div class="chat-body" ref="chatBodyRef">
        <!-- Пустое состояние -->
        <div v-if="messages.length === 0" class="empty-state">
          <svg viewBox="0 0 24 24" fill="none" stroke="currentColor"
               stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round">
            <path d="M21 15a2 2 0 01-2 2H7l-4 4V5a2 2 0 012-2h14a2 2 0 012 2z" />
          </svg>
          <p>Нет сообщений.<br>Начните диалог!</p>
        </div>

        <!-- Сообщения -->
        <template v-for="(msg, idx) in messages" :key="msg.key || idx">
          <!-- Разделитель дат -->
          <div
            v-if="idx === 0 || getDateLabel(msg.sent_at) !== getDateLabel(messages[idx - 1].sent_at)"
            class="date-sep"
          >
            {{ getDateLabel(msg.sent_at) }}
          </div>

          <div class="msg" :class="{ own: msg.isOwn, sending: msg.sending, failed: msg.failed }"
               :data-msg-id="msg.message_id">
            <div class="msg-avatar">{{ getInitials(msg.sender_name, msg.isOwn) }}</div>
            <div class="msg-content">
              <div class="msg-meta">
                <span class="msg-name">{{ msg.sender_name || (msg.isOwn ? session.userName : '?') }}</span>
                <span class="msg-time">{{ formatTime(msg.sent_at) }}</span>
              </div>
              <div class="msg-bubble">
                {{ msg.text_content }}
                <a
                  v-if="msg.attached_file_path"
                  class="attach-chip attach-download"
                  :href="`${API_BASE}/files/rawdownload?path=${encodeURIComponent(msg.attached_file_path)}&user_id=${session.userId}`"
                  :download="msg.attached_file_path.split('/').pop()"
                  target="_blank"
                >
                  <svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" y1="15" x2="12" y2="3"/></svg>
                  {{ msg.attached_file_path.split('/').pop() }}
                </a>
              </div>
            </div>
          </div>
        </template>
      </div>

      <!-- Поле ввода -->
      <div class="chat-input-area">
        <div v-if="selectedFile" class="file-preview-bar">
          <div class="file-tag">
            📄 {{ selectedFile.name }}
            <button @click="selectedFile = null">×</button>
          </div>
        </div>
        <div class="input-row">
          <button class="input-action-btn" title="Прикрепить файл" @click="$refs.fileInput.click()">📎</button>
          <input type="file" ref="fileInput" style="display:none" @change="onFileChange" />
          <textarea
            ref="msgTextRef"
            v-model="messageText"
            placeholder="Введите сообщение... (Enter — отправить, Shift+Enter — новая строка)"
            rows="1"
            @keydown.enter.exact.prevent="sendMessage"
            @input="autoResize"
          ></textarea>
          <button class="send-btn" :disabled="sending" @click="sendMessage" title="Отправить">
            <svg viewBox="0 0 24 24" fill="none" stroke="currentColor"
                 stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
              <line x1="22" y1="2" x2="11" y2="13" />
              <polygon points="22 2 15 22 11 13 2 9 22 2" />
            </svg>
          </button>
        </div>
      </div>
    </div>

    <!-- Toast -->
    <div class="toast" :class="{ show: toastVisible }" :style="{ background: toastError ? '#dc2626' : '#16a34a' }">
      {{ toastText }}
    </div>
  </div>
</template>

<script setup>
import { ref, computed, watch, onMounted, onUnmounted, nextTick } from 'vue'
import AppSidebar from '../components/AppSidebar.vue'
import { useSessionStore } from '../stores/session.js'
import { API_BASE } from '../api.js'

const session = useSessionStore()

// ── Мобайл: переключение панелей ─────────────────────────────────────────────
const isMobile      = ref(window.innerWidth <= 768)
const showChatList  = ref(true)  // на мобайле: показывать список или область чата

function onWindowResize() {
  const wasMobile = isMobile.value
  isMobile.value  = window.innerWidth <= 768
  if (wasMobile && !isMobile.value) showChatList.value = true
}

const POLL_INTERVAL = 3000

// ── Данные чатов ─────────────────────────────────────────────────────────────
const chats        = ref([])
const loadingChats = ref(false)

function chatInitials(name) {
  return name.trim().split(/\s+/).slice(0, 2).map(w => w[0]).join('').toUpperCase() || '?'
}

async function loadChats() {
  const userId = session.userId
  if (!userId || userId <= 0) { return }
  loadingChats.value = true
  try {
    const res = await fetch(`${API_BASE}/messenger/chats?user_id=${userId}`)
    if (!res.ok) { return }
    const data = await res.json()
    chats.value = (data.chats || []).map(c => ({
      ...c,
      initials: chatInitials(c.name),
    }))
    if (chats.value.length > 0 && currentChatId.value === null) {
      currentChatId.value = chats.value[0].id
      startPolling()
    }
  } catch {
    // ignore
  } finally {
    loadingChats.value = false
  }
}

// ── Создание чата ─────────────────────────────────────────────────────────────
const employees = ref([])

async function loadEmployees() {
  try {
    const res = await fetch(`${API_BASE}/boards/employees`)
    if (!res.ok) { return }
    const data = await res.json()
    employees.value = data.employees || []
  } catch {
    // ignore
  }
}

const newChatModal = ref({
  show: false,
  name: '',
  search: '',
  selectedIds: [],
  loading: false,
  error: '',
})

function openNewChatModal() {
  newChatModal.value = { show: true, name: '', search: '', selectedIds: [], loading: false, error: '' }
  if (employees.value.length === 0) { loadEmployees() }
}

function closeNewChatModal() {
  newChatModal.value.show = false
}

async function submitNewChat() {
  const modal = newChatModal.value
  if (!modal.name.trim()) { modal.error = 'Введите название чата'; return }
  modal.error = ''
  modal.loading = true
  try {
    const res = await fetch(`${API_BASE}/messenger/chats/create`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({
        name: modal.name.trim(),
        creator_id: session.userId,
        member_ids: modal.selectedIds,
      }),
    })
    const data = await res.json()
    if (!res.ok) { modal.error = data.error || `Ошибка ${res.status}`; return }
    closeNewChatModal()
    await loadChats()
    if (data.chat_id) {
      const created = chats.value.find(c => c.id === data.chat_id)
      if (created) { selectChat(created) }
    }
  } catch {
    modal.error = 'Нет связи с сервером'
  } finally {
    modal.loading = false
  }
}

const filteredModalEmployees = computed(() => {
  const q = newChatModal.value.search.trim().toLowerCase()
  const list = employees.value.filter(e => e.id !== session.userId)
  if (!q) { return list }
  return list.filter(e =>
    (e.full_name || '').toLowerCase().includes(q) ||
    (e.position  || '').toLowerCase().includes(q)
  )
})

// ── Состояние ─────────────────────────────────────────────────────────────────
const searchQuery   = ref('')
const currentChatId = ref(null)
const messages      = ref([])
const messageText   = ref('')
const selectedFile  = ref(null)
const sending       = ref(false)
const chatPreviews  = ref({})
const lastMessageId = ref(0)

// ── Toast ─────────────────────────────────────────────────────────────────────
const toastText    = ref('')
const toastError   = ref(true)
const toastVisible = ref(false)
let toastTimer = null

function showToast(text, isError = true) {
  toastText.value  = text
  toastError.value = isError
  toastVisible.value = true
  if (toastTimer) { clearTimeout(toastTimer) }
  toastTimer = setTimeout(() => { toastVisible.value = false }, 3500)
}

// ── DOM refs ──────────────────────────────────────────────────────────────────
const chatBodyRef = ref(null)
const msgTextRef  = ref(null)
const fileInput   = ref(null)

// ── Computed ──────────────────────────────────────────────────────────────────
const filteredChats = computed(() => {
  const q = searchQuery.value.trim().toLowerCase()
  if (!q) { return chats.value }
  return chats.value.filter(c => c.name.toLowerCase().includes(q))
})

const currentChat = computed(() => chats.value.find(c => c.id === currentChatId.value))

// ── Поллинг ───────────────────────────────────────────────────────────────────
let pollTimer = null

function startPolling() {
  if (pollTimer) { clearInterval(pollTimer) }
  pollMessages()
  pollTimer = setInterval(pollMessages, POLL_INTERVAL)
}

async function pollMessages() {
  try {
    const url = `${API_BASE}/messenger/history` +
      `?chat_id=${currentChatId.value}` +
      `&after_message_id=${lastMessageId.value}` +
      `&limit=50`

    const response = await fetch(url)
    if (!response.ok) { return }

    const data = await response.json()
    const incoming = data.messages || []

    for (const msg of incoming) {
      if (msg.message_id <= lastMessageId.value) { continue }

      // Проверяем, не отрисовано ли уже (оптимистичный рендер)
      const exists = messages.value.some(m => m.message_id === msg.message_id)
      if (exists) {
        if (msg.message_id > lastMessageId.value) { lastMessageId.value = msg.message_id }
        continue
      }

      const isOwn = session.userId !== null && msg.sender_id === session.userId
      messages.value.push({ ...msg, isOwn, key: `msg-${msg.message_id}` })

      if (msg.message_id > lastMessageId.value) {
        lastMessageId.value = msg.message_id
      }
    }

    if (incoming.length > 0) {
      const last = incoming[incoming.length - 1]
      if (last.text_content) {
        chatPreviews.value[currentChatId.value] = last.text_content.slice(0, 40)
      }
    }

    await nextTick()
    scrollToBottom()
  } catch {
    // Молча — временные сбои не критичны
  }
}

function scrollToBottom() {
  if (chatBodyRef.value) {
    chatBodyRef.value.scrollTop = chatBodyRef.value.scrollHeight
  }
}

// ── Выбор чата ────────────────────────────────────────────────────────────────
function selectChat(chat) {
  if (chat.id === currentChatId.value) {
    if (isMobile.value) showChatList.value = false
    return
  }
  currentChatId.value = chat.id
  messages.value = []
  lastMessageId.value = 0
  startPolling()
  if (isMobile.value) showChatList.value = false
}

// ── Файл ─────────────────────────────────────────────────────────────────────
function onFileChange(e) {
  const file = e.target.files[0]
  e.target.value = ''
  if (!file) { return }
  if (file.name.length > 1024) { showToast('Имя файла слишком длинное'); return }
  selectedFile.value = file
}

// ── Автоматическое растяжение textarea ────────────────────────────────────────
function autoResize() {
  const el = msgTextRef.value
  if (!el) { return }
  el.style.height = 'auto'
  el.style.height = Math.min(el.scrollHeight, 140) + 'px'
}

// ── Отправка ─────────────────────────────────────────────────────────────────
async function sendMessage() {
  const userId = session.userId
  if (!userId || userId <= 0) {
    showToast('Необходимо авторизоваться')
    return
  }

  const textContent = messageText.value.trim()
  const attachedFilePath = selectedFile.value ? selectedFile.value.name : ''

  if (!textContent && !attachedFilePath) {
    showToast('Введите сообщение или прикрепите файл')
    return
  }

  sending.value = true

  const userName = session.userName || `Сотрудник #${userId}`
  const payload = {
    requestType: 'sendMessage',
    sender_id: userId,
    sender_name: userName,
    chat_id: currentChatId.value,
    text_content: textContent,
    attached_file_path: attachedFilePath,
  }

  // Оптимистичный рендер
  const tempKey = `temp-${Date.now()}`
  const tempMsg = {
    key: tempKey,
    sender_name: userName,
    text_content: textContent,
    attached_file_path: attachedFilePath,
    sent_at: null,
    isOwn: true,
    sending: true,
    failed: false,
    message_id: null,
  }
  messages.value.push(tempMsg)
  messageText.value = ''
  selectedFile.value = null
  if (msgTextRef.value) { msgTextRef.value.style.height = 'auto' }
  await nextTick()
  scrollToBottom()

  try {
    const response = await fetch(`${API_BASE}/messenger/send`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(payload),
    })

    const data = await response.json()
    const idx = messages.value.findIndex(m => m.key === tempKey)

    if (!response.ok) {
      if (idx !== -1) {
        messages.value[idx].sending = false
        messages.value[idx].failed = true
      }
      showToast('Ошибка: ' + (data.error || `HTTP ${response.status}`))
    } else {
      if (idx !== -1) {
        messages.value[idx].sending = false
        if (data.message_id) {
          messages.value[idx].message_id = data.message_id
          if (data.message_id > lastMessageId.value) {
            lastMessageId.value = data.message_id
          }
        }
      }
    }
  } catch {
    const idx = messages.value.findIndex(m => m.key === tempKey)
    if (idx !== -1) {
      messages.value[idx].sending = false
      messages.value[idx].failed = true
    }
    showToast('Нет связи с сервером')
  } finally {
    sending.value = false
    if (msgTextRef.value) { msgTextRef.value.focus() }
  }
}

// ── Хелперы ───────────────────────────────────────────────────────────────────
function formatTime(unixSec) {
  if (!unixSec) { return '' }
  return new Date(unixSec * 1000).toLocaleTimeString('ru-RU', { hour: '2-digit', minute: '2-digit' })
}

function getDateLabel(unixSec) {
  if (!unixSec) { return 'Сегодня' }
  const d = new Date(unixSec * 1000)
  const today = new Date()
  const yesterday = new Date(today)
  yesterday.setDate(today.getDate() - 1)
  if (d.toDateString() === today.toDateString()) { return 'Сегодня' }
  if (d.toDateString() === yesterday.toDateString()) { return 'Вчера' }
  return d.toLocaleDateString('ru-RU', { day: 'numeric', month: 'long' })
}

function getInitials(name, isOwn) {
  const n = name || (isOwn ? session.userName : '?')
  return n.trim().split(' ').slice(0, 2).map(w => w[0]).join('').toUpperCase()
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────
onMounted(() => {
  loadChats()
  window.addEventListener('resize', onWindowResize)
})

onUnmounted(() => {
  if (pollTimer) { clearInterval(pollTimer) }
  if (toastTimer) { clearTimeout(toastTimer) }
  window.removeEventListener('resize', onWindowResize)
})
</script>

<style scoped>
.app-layout {
  height: 100vh;
  height: 100dvh;
  display: flex;
  overflow: hidden;
}

/* ── Панель чатов ── */
.chat-list-panel {
  width: 240px;
  background: var(--surface);
  border-right: 1px solid var(--border);
  display: flex;
  flex-direction: column;
  flex-shrink: 0;
  transition: background var(--transition), border-color var(--transition);
}

.chat-list-header {
  height: 60px;
  padding: 0 20px;
  display: flex;
  align-items: center;
  border-bottom: 1px solid var(--border);
  flex-shrink: 0;
}

.chat-list-header h2 {
  font-size: 1rem;
  font-weight: 700;
  color: var(--text);
}

.chat-search {
  padding: 12px 16px;
  border-bottom: 1px solid var(--border);
}

.chat-search input {
  width: 100%;
  padding: 8px 12px;
  border: 1.5px solid var(--border);
  border-radius: var(--radius-sm);
  background: var(--surface-alt);
  color: var(--text);
  font-size: 0.875rem;
  outline: none;
  transition: border-color var(--transition), background var(--transition);
}

.chat-search input:focus {
  border-color: var(--accent);
  background: var(--surface);
}

.chat-search input::placeholder { color: var(--text-muted); }

.chat-list {
  flex: 1;
  overflow-y: auto;
  padding: 8px;
}

.chat-item {
  display: flex;
  align-items: center;
  gap: 12px;
  padding: 12px;
  border-radius: var(--radius-sm);
  cursor: pointer;
  transition: background var(--transition);
}

.chat-item:hover { background: var(--surface-alt); }

.chat-item.active {
  background: var(--accent-glow);
  border: 1px solid rgba(124, 58, 237, 0.3);
}

.chat-avatar {
  width: 44px;
  height: 44px;
  border-radius: 50%;
  background: var(--accent);
  color: var(--accent-fg);
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 12px;
  font-weight: 700;
  flex-shrink: 0;
}

.chat-info { flex: 1; min-width: 0; }

.chat-name {
  font-size: 0.9rem;
  font-weight: 600;
  color: var(--text);
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}

.chat-preview {
  font-size: 0.8rem;
  color: var(--text-muted);
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
  margin-top: 2px;
}

/* ── Область чата ── */
.chat-area {
  flex: 1;
  display: flex;
  flex-direction: column;
  overflow: hidden;
}

.chat-header {
  height: 60px;
  background: var(--surface);
  border-bottom: 1px solid var(--border);
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 0 24px;
  flex-shrink: 0;
  transition: background var(--transition), border-color var(--transition);
}

.chat-header-left {
  display: flex;
  align-items: center;
  gap: 12px;
}

.chat-header-avatar {
  width: 36px;
  height: 36px;
  border-radius: 50%;
  background: var(--accent);
  color: var(--accent-fg);
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 12px;
  font-weight: 700;
}

.chat-title {
  font-size: 1rem;
  font-weight: 700;
  color: var(--text);
}

.chat-header-right {
  display: flex;
  align-items: center;
  gap: 12px;
}

.profile-btn {
  width: 38px;
  height: 38px;
  background: var(--surface-alt);
  border-radius: 50%;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 18px;
  text-decoration: none;
  transition: background var(--transition);
  color: var(--text);
  border: 1.5px solid var(--border);
}

.profile-btn:hover { background: var(--border); }

/* ── Сообщения ── */
.chat-body {
  flex: 1;
  overflow-y: auto;
  padding: 20px 24px;
  background: var(--chat-bg);
  display: flex;
  flex-direction: column;
  gap: 2px;
  transition: background var(--transition);
}

.empty-state {
  flex: 1;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  color: var(--text-muted);
  gap: 12px;
  padding: 40px;
  margin: auto;
}

.empty-state svg {
  width: 64px;
  height: 64px;
  color: var(--border);
}

.empty-state p {
  font-size: 0.9rem;
  text-align: center;
}

.date-sep {
  text-align: center;
  font-size: 0.75rem;
  color: var(--text-muted);
  padding: 12px 0 4px;
  position: relative;
}

.date-sep::before,
.date-sep::after {
  content: '';
  position: absolute;
  top: 50%;
  width: 30%;
  height: 1px;
  background: var(--border);
}

.date-sep::before { left: 0; }
.date-sep::after  { right: 0; }

.msg {
  display: flex;
  gap: 10px;
  align-items: flex-end;
  max-width: 72%;
  margin-bottom: 6px;
  animation: fadeIn 0.18s ease;
}

@keyframes fadeIn {
  from { opacity: 0; transform: translateY(6px); }
  to   { opacity: 1; transform: translateY(0); }
}

.msg.own {
  flex-direction: row-reverse;
  align-self: flex-end;
}

.msg-avatar {
  width: 32px;
  height: 32px;
  border-radius: 50%;
  background: var(--surface-alt);
  color: var(--text-muted);
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 11px;
  font-weight: 700;
  flex-shrink: 0;
  border: 1px solid var(--border);
}

.msg.own .msg-avatar {
  background: var(--accent);
  color: var(--accent-fg);
  border-color: transparent;
}

.msg-content { display: flex; flex-direction: column; gap: 2px; }
.msg.own .msg-content { align-items: flex-end; }

.msg-meta {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 0 4px;
}

.msg-name  { font-size: 0.75rem; font-weight: 600; color: var(--text-muted); }
.msg-time  { font-size: 0.7rem;  color: var(--text-muted); }

.msg-bubble {
  padding: 10px 14px;
  border-radius: 14px;
  font-size: 0.9rem;
  line-height: 1.5;
  word-break: break-word;
  white-space: pre-wrap;
  background: var(--bubble-in);
  color: var(--bubble-in-fg);
  border: 1px solid var(--border);
  border-bottom-left-radius: 4px;
}

.msg.own .msg-bubble {
  background: var(--bubble-out);
  color: var(--bubble-out-fg);
  border-color: transparent;
  border-bottom-right-radius: 4px;
  border-bottom-left-radius: 14px;
}

.msg.sending .msg-bubble { opacity: 0.6; }

.msg.failed .msg-bubble {
  border: 1.5px dashed var(--danger);
  opacity: 0.8;
}

.attach-chip { font-size: 0.8rem; margin-top: 4px; opacity: 0.85; }
.attach-download {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  color: var(--accent, #7c3aed);
  text-decoration: none;
  cursor: pointer;
}
.attach-download:hover { opacity: 0.8; }

/* ── Поле ввода ── */
.chat-input-area {
  background: var(--surface);
  border-top: 1px solid var(--border);
  padding: 12px 16px 14px;
  flex-shrink: 0;
  transition: background var(--transition), border-color var(--transition);
}

.file-preview-bar { margin-bottom: 8px; }

.file-tag {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  background: var(--accent-glow);
  border: 1px solid var(--accent);
  border-radius: 20px;
  padding: 4px 10px;
  font-size: 0.8rem;
  color: var(--text);
}

.file-tag button {
  background: none;
  border: none;
  cursor: pointer;
  color: var(--text-muted);
  font-size: 1.1rem;
  line-height: 1;
  padding: 0;
}

.file-tag button:hover { color: var(--danger); }

.input-row {
  display: flex;
  align-items: flex-end;
  gap: 10px;
}

.input-action-btn {
  width: 40px;
  height: 40px;
  border: 1.5px solid var(--border);
  border-radius: var(--radius-sm);
  background: var(--surface-alt);
  color: var(--text-muted);
  cursor: pointer;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 18px;
  transition: background var(--transition), border-color var(--transition);
  flex-shrink: 0;
}

.input-action-btn:hover {
  background: var(--border);
  border-color: var(--accent);
  color: var(--accent);
}

textarea {
  flex: 1;
  padding: 10px 14px;
  border: 1.5px solid var(--border);
  border-radius: var(--radius-sm);
  background: var(--surface-alt);
  color: var(--text);
  font-size: 0.9rem;
  resize: none;
  outline: none;
  line-height: 1.5;
  min-height: 42px;
  max-height: 140px;
  overflow-y: auto;
  font-family: inherit;
  transition: border-color var(--transition), background var(--transition), box-shadow var(--transition);
}

textarea:focus {
  border-color: var(--accent);
  box-shadow: 0 0 0 3px var(--accent-glow);
  background: var(--surface);
}

textarea::placeholder { color: var(--text-muted); }

.send-btn {
  width: 42px;
  height: 42px;
  background: var(--accent);
  border: none;
  border-radius: var(--radius-sm);
  cursor: pointer;
  display: flex;
  align-items: center;
  justify-content: center;
  transition: background var(--transition), box-shadow var(--transition), transform var(--transition);
  flex-shrink: 0;
}

.send-btn svg { width: 20px; height: 20px; color: white; }

.send-btn:hover:not(:disabled) {
  background: var(--accent-hover);
  box-shadow: 0 4px 12px var(--accent-glow);
  transform: scale(1.05);
}

.send-btn:active:not(:disabled) { transform: scale(0.97); }

.send-btn:disabled {
  opacity: 0.5;
  cursor: not-allowed;
}

/* ══════════════════════════════════════════════════════════
   МОБАЙЛ (≤ 768px)
══════════════════════════════════════════════════════════ */
@media (max-width: 768px) {
  .app-layout { position: relative; overflow: hidden; }

  /* Список чатов — на всю ширину, поверх chat-area */
  .chat-list-panel {
    position: absolute;
    inset: 0;
    width: 100%;
    z-index: 20;
    transition: transform 0.25s ease;
  }

  .chat-list-panel.mobile-hidden {
    transform: translateX(-100%);
    pointer-events: none;
  }

  /* Область чата — на всю ширину */
  .chat-area {
    width: 100%;
    flex: 1;
  }

  .chat-area.mobile-hidden { display: none; }

  /* Кнопка «назад» в шапке чата */
  .back-to-chats-btn {
    display: flex;
    align-items: center;
    justify-content: center;
    width: 36px;
    height: 36px;
    border: none;
    background: transparent;
    color: var(--text-muted);
    cursor: pointer;
    border-radius: 8px;
    flex-shrink: 0;
    transition: background var(--transition), color var(--transition);
  }
  .back-to-chats-btn:hover { background: var(--surface-alt); color: var(--text); }

  /* Чуть меньше пузырей */
  .msg { max-width: 88%; }
  .chat-body { padding: 12px 12px; }
}

/* ── Toast ── */
.toast {
  position: fixed;
  bottom: 24px;
  left: 50%;
  transform: translateX(-50%) translateY(20px);
  color: white;
  padding: 10px 20px;
  border-radius: 20px;
  font-size: 0.875rem;
  opacity: 0;
  transition: opacity 0.25s, transform 0.25s;
  pointer-events: none;
  z-index: 9999;
  white-space: nowrap;
}

.toast.show {
  opacity: 1;
  transform: translateX(-50%) translateY(0);
}

/* ── Кнопка нового чата ── */
.new-chat-btn {
  margin-left: auto;
  width: 28px;
  height: 28px;
  border: 1.5px solid var(--border);
  border-radius: 8px;
  background: var(--surface-alt);
  color: var(--text-muted);
  cursor: pointer;
  display: flex;
  align-items: center;
  justify-content: center;
  transition: background var(--transition), color var(--transition), border-color var(--transition);
  flex-shrink: 0;
}
.new-chat-btn:hover { background: var(--accent-glow); color: var(--accent); border-color: var(--accent); }

/* ── Загрузка чатов ── */
.chat-list-loading {
  padding: 16px;
  font-size: 0.85rem;
  color: var(--text-muted);
  text-align: center;
}

/* ── Модальное окно ── */
.modal-backdrop {
  position: fixed;
  inset: 0;
  background: rgba(0,0,0,0.45);
  display: flex;
  align-items: center;
  justify-content: center;
  z-index: 1000;
}

.modal-card {
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: var(--radius);
  padding: 24px;
  width: 360px;
  max-width: calc(100vw - 32px);
  display: flex;
  flex-direction: column;
  gap: 16px;
}

.modal-card h3 {
  font-size: 1rem;
  font-weight: 700;
  color: var(--text);
  margin: 0;
}

.modal-field {
  display: flex;
  flex-direction: column;
  gap: 6px;
}

.modal-field label {
  font-size: 0.8rem;
  font-weight: 600;
  color: var(--text-muted);
}

.modal-field input[type="text"] {
  padding: 8px 12px;
  border: 1.5px solid var(--border);
  border-radius: var(--radius-sm);
  background: var(--surface-alt);
  color: var(--text);
  font-size: 0.875rem;
  outline: none;
  transition: border-color var(--transition);
}
.modal-field input[type="text"]:focus { border-color: var(--accent); }

.emp-list {
  max-height: 180px;
  overflow-y: auto;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  padding: 4px;
  display: flex;
  flex-direction: column;
  gap: 2px;
  background: var(--surface-alt);
}

.emp-check-row {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 6px 8px;
  border-radius: 6px;
  cursor: pointer;
  font-size: 0.85rem;
  color: var(--text);
  transition: background var(--transition);
}
.emp-check-row:hover { background: var(--accent-glow); }
.emp-check-row input[type="checkbox"] { accent-color: var(--accent); flex-shrink: 0; }

.emp-pos {
  font-size: 0.75rem;
  color: var(--text-muted);
  margin-left: auto;
}

.emp-empty {
  padding: 8px;
  font-size: 0.8rem;
  color: var(--text-muted);
  text-align: center;
}

.modal-error {
  font-size: 0.8rem;
  color: var(--danger, #dc2626);
}

.modal-actions {
  display: flex;
  justify-content: flex-end;
  gap: 10px;
}

.btn-cancel {
  padding: 8px 16px;
  border: 1.5px solid var(--border);
  border-radius: var(--radius-sm);
  background: transparent;
  color: var(--text-muted);
  font-size: 0.875rem;
  cursor: pointer;
  transition: background var(--transition);
}
.btn-cancel:hover { background: var(--surface-alt); }

.btn-create {
  padding: 8px 16px;
  border: none;
  border-radius: var(--radius-sm);
  background: var(--accent);
  color: white;
  font-size: 0.875rem;
  cursor: pointer;
  font-weight: 600;
  transition: background var(--transition);
}
.btn-create:hover:not(:disabled) { background: var(--accent-hover); }
.btn-create:disabled { opacity: 0.5; cursor: not-allowed; }
</style>