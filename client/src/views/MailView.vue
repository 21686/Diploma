
<script setup>
import { ref, computed, onMounted } from 'vue'
import { useI18n } from 'vue-i18n'
import { useSessionStore } from '@/stores/session'
import AppSidebar from '@/components/AppSidebar.vue'
import { getApiBase, apiFetch } from '@/api.js'

const { t, locale } = useI18n()
const session = useSessionStore()

const isMobile = ref(window.innerWidth <= 768)
window.addEventListener('resize', () => { isMobile.value = window.innerWidth <= 768 })

const mobileFolderOpen = ref(false)

const folderPanelCollapsed = ref(
  localStorage.getItem('mailFolderPanelCollapsed') === 'true'
)

// На мобайле имена папок всегда показываются (панель — оверлей, не свёрнутый сайдбар)
const showFolderNames = computed(() => isMobile.value || !folderPanelCollapsed.value)
function toggleFolderPanel() {
  if (isMobile.value) {
    mobileFolderOpen.value = !mobileFolderOpen.value
  } else {
    folderPanelCollapsed.value = !folderPanelCollapsed.value
    localStorage.setItem('mailFolderPanelCollapsed', String(folderPanelCollapsed.value))
  }
}

// ── State ────────────────────────────────────────────────────────────
const folders        = ref([])
const mails          = ref([])
const selectedMail   = ref(null)
const activeFolderId = ref(null)
const userPosition   = ref('')

// Режимы: 'list' | 'view' | 'compose' | 'reply'
const viewMode = ref('list')

const compose = ref({
  to: '',
  subject: '',
  body: '',
  signature: '',
  attachedFiles: [], // массив File-объектов
})

const replyTo = ref(null) // письмо, на которое отвечаем

const isDragOver   = ref(false)
const fileInputRef = ref(null)
const toast        = ref({ show: false, message: '', type: 'success' })

// ── Computed ─────────────────────────────────────────────────────────
const activeFolderName = computed(() => {
  if (!activeFolderId.value) return t('mail.allMail')
  const f = folders.value.find(f => f.folder_id === activeFolderId.value)
  return f ? f.name : t('mail.title')
})

const unreadCount = computed(() =>
  mails.value.filter(m => !m.is_read).length
)

// ── Init ─────────────────────────────────────────────────────────────
onMounted(async () => {
  await loadFolders()
  await loadUserPosition()
})

async function loadFolders() {
  try {
    const response = await apiFetch(`${getApiBase()}/mail/folders?user_id=${session.userId}`)
    if (!response.ok) {
      showToast(t('common.error'), 'error')
      return
    }
    const data = await response.json()
    folders.value = data.folders || []
    if (folders.value.length > 0) {
      activeFolderId.value = null
      await loadMails(null)
    }
  } catch (e) {
    showToast(t('common.error'), 'error')
  }
}

async function loadUserPosition() {
  if (!session.userId) return
  try {
    const response = await apiFetch(`${getApiBase()}/profile?user_id=${session.userId}`)
    const data = await response.json()
    userPosition.value = data.position || ''
  } catch (_) {}
}

async function loadMails(folderId) {
  activeFolderId.value = folderId
  try {
    const params = new URLSearchParams({ user_id: session.userId, limit: 100 })
    if (folderId) params.set('folder_id', folderId)

    const response = await apiFetch(`${getApiBase()}/mail/list?${params}`)
    if (!response.ok) {
      showToast(t('common.error'), 'error')
      return
    }
    const data = await response.json()
    mails.value = data.mails || []
    viewMode.value = 'list'
    selectedMail.value = null
  } catch (e) {
    showToast(t('common.error'), 'error')
  }
}

// ── Mail actions ─────────────────────────────────────────────────────
async function openMail(mail) {
  selectedMail.value = mail
  viewMode.value = 'view'
  if (!mail.is_read) {
    await markRead(mail)
  }
}

async function markRead(mail) {
  try {
    await apiFetch(`${getApiBase()}/mail/read`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ mail_id: mail.mail_id }),
    })
    mail.is_read = true
  } catch (_) {}
}

async function deleteMail(mailId) {
  try {
    await apiFetch(`${getApiBase()}/mail/delete?mail_id=${mailId}`, { method: 'DELETE' })
    mails.value = mails.value.filter(m => m.mail_id !== mailId)
    viewMode.value = 'list'
    selectedMail.value = null
    showToast(t('common.success'))
  } catch (_) {
    showToast(t('common.error'), 'error')
  }
}

// ── Move mail between folders ─────────────────────────────────────────
const showMoveMenu = ref(false)

function toggleMoveMenu() {
  showMoveMenu.value = !showMoveMenu.value
}

async function moveMailTo(folderId) {
  if (!selectedMail.value) return
  showMoveMenu.value = false
  const mailId = selectedMail.value.mail_id
  try {
    const response = await apiFetch(`${getApiBase()}/mail/move`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ mail_id: mailId, folder_id: folderId }),
    })
    if (!response.ok) {
      showToast(t('common.error'), 'error')
      return
    }
    const data = await response.json().catch(() => ({}))
    if (data && data.error) {
      showToast(data.error, 'error')
      return
    }
    if (activeFolderId.value && activeFolderId.value !== folderId) {
      mails.value = mails.value.filter(m => m.mail_id !== mailId)
    } else {
      selectedMail.value.folder_id = folderId
    }
    viewMode.value = 'list'
    selectedMail.value = null
    showToast(t('common.success'))
  } catch (_) {
    showToast(t('common.error'), 'error')
  }
}

// ── Reply ─────────────────────────────────────────────────────────────
function openReply(mail) {
  replyTo.value = mail
  compose.value = {
    to: mail.sender_email,
    subject: mail.subject.startsWith('Re:') ? mail.subject : 'Re: ' + mail.subject,
    body: '',
    signature: buildSignature(),
    attachedFiles: [],
  }
  viewMode.value = 'reply'
}

// ── Compose ───────────────────────────────────────────────────────────
function openCompose() {
  replyTo.value = null
  compose.value = { to: '', subject: '', body: '', signature: buildSignature(), attachedFiles: [] }
  viewMode.value = 'compose'
}

function buildSignature() {
  const lines = [t('mail.signaturePlaceholder') + ',', session.userName]
  if (userPosition.value) lines.push(userPosition.value)
  return lines.join('\n')
}

async function sendMail() {
  if (!compose.value.to.trim()) {
    showToast(t('mail.toPlaceholder'), 'error')
    return
  }

  const sig = compose.value.signature ? '\n\n' + compose.value.signature : ''
  const bodyWithSig = compose.value.body + sig

  // Загружаем вложения на сервер. В письмо сохраняем относительные
  // пути — они используются на стороне получателя для скачивания.
  const uploadedPaths = []
  for (const file of compose.value.attachedFiles) {
    try {
      const form = new FormData()
      form.append('user_id', String(session.userId))
      // original_name перед file — Crow надёжнее парсит текстовые
      // части ДО бинарных в multipart-форме.
      form.append('original_name', file.name || '')
      form.append('file', file, file.name || '')
      const uploadRes = await apiFetch(`${getApiBase()}/attachments/upload`, {
        method: 'POST',
        body: form,
      })
      if (!uploadRes.ok) {
        showToast(`${t('messenger.attachmentSend')}: ${file.name}`, 'error')
        return
      }
      const uploadData = await uploadRes.json()
      if (uploadData.path) {
        uploadedPaths.push(uploadData.path)
      }
    } catch (_) {
      showToast(`${t('messenger.attachmentError')}: ${file.name}`, 'error')
      return
    }
  }

  const payload = {
    sender_id:      session.userId,
    sender_email:   session.userEmail,
    sender_name:    session.userName,
    receiver_email: compose.value.to.trim(),
    subject:        compose.value.subject,
    body:           bodyWithSig,
    attached_files: uploadedPaths, // массив путей — нормализуется в request_router
  }

  try {
    const response = await apiFetch(`${getApiBase()}/mail/send`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(payload),
    })

    if (!response.ok) {
      const err = await response.json()
      showToast(err.error || t('mail.sendFailed'), 'error')
      return
    }

    showToast(t('mail.sent_ok'))
    viewMode.value = 'list'
    replyTo.value = null
    await loadFolders()
  } catch (_) {
    showToast(t('auth.connectionError'), 'error')
  }
}

// ── File upload ───────────────────────────────────────────────────────
function triggerFileInput() {
  fileInputRef.value?.click()
}

function handleDrop(event) {
  isDragOver.value = false
  applyFiles(Array.from(event.dataTransfer.files))
}

function handleFileSelect(event) {
  applyFiles(Array.from(event.target.files))
  event.target.value = ''
}

function applyFiles(files) {
  compose.value.attachedFiles = [...compose.value.attachedFiles, ...files]
}

function removeFile(index) {
  compose.value.attachedFiles.splice(index, 1)
}

// ── Folder management ─────────────────────────────────────────────────
const newFolderName  = ref('')
const showFolderInput = ref(false)
const renamingFolder = ref(null)
const renameValue    = ref('')

async function createFolder() {
  if (!newFolderName.value.trim()) return
  try {
    const response = await apiFetch(`${getApiBase()}/mail/folders/create`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ user_id: session.userId, name: newFolderName.value }),
    })
    if (!response.ok) {
      showToast(t('common.error'), 'error')
      return
    }
    newFolderName.value = ''
    showFolderInput.value = false
    await loadFolders()
  } catch (_) {
    showToast(t('common.error'), 'error')
  }
}

async function renameFolder(folder) {
  if (!renameValue.value.trim()) return
  try {
    await apiFetch(`${getApiBase()}/mail/folders/rename`, {
      method: 'PUT',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ folder_id: folder.folder_id, new_name: renameValue.value }),
    })
    renamingFolder.value = null
    renameValue.value = ''
    await loadFolders()
  } catch (_) {
    showToast(t('common.error'), 'error')
  }
}

async function deleteFolder(folderId) {
  try {
    await apiFetch(`${getApiBase()}/mail/folders/delete?folder_id=${folderId}`, { method: 'DELETE' })
    await loadFolders()
  } catch (_) {
    showToast(t('common.error'), 'error')
  }
}

// ── Helpers ───────────────────────────────────────────────────────────
function formatDate(ts) {
  if (!ts) return ''
  const tag = locale.value === 'en' ? 'en-US' : 'ru-RU'
  return new Date(ts * 1000).toLocaleString(tag, {
    day: '2-digit', month: '2-digit', year: 'numeric',
    hour: '2-digit', minute: '2-digit',
  })
}

function showToast(message, type = 'success') {
  toast.value = { show: true, message, type }
  setTimeout(() => { toast.value.show = false }, 3000)
}
</script>

<template>
  <div class="page-layout">
    <AppSidebar />

    <div class="mail-layout">

      <!-- Бэкдроп для мобильной панели папок -->
      <div
        v-if="isMobile && mobileFolderOpen"
        class="mobile-backdrop"
        @click="mobileFolderOpen = false"
      ></div>

      <!-- ── Sidebar: папки ─────────────────────────────────────────── -->
      <aside
        class="folders-panel"
        :class="{
          collapsed: !isMobile && folderPanelCollapsed,
          'mobile-open': isMobile && mobileFolderOpen,
        }"
      >
        <div class="panel-header">
          <button v-if="showFolderNames" class="compose-btn" @click="openCompose">{{ t('mail.compose') }}</button>
          <button v-else class="compose-btn compose-btn-icon" :title="t('mail.compose')" @click="openCompose">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
              <path d="M11 4H4a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2v-7"/>
              <path d="M18.5 2.5a2.121 2.121 0 0 1 3 3L12 15l-4 1 1-4 9.5-9.5z"/>
            </svg>
          </button>
          <button class="panel-toggle" @click="toggleFolderPanel" :title="folderPanelCollapsed ? t('nav.expand') : t('nav.collapse')">
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
              <polyline v-if="folderPanelCollapsed" points="9,18 15,12 9,6"/>
              <polyline v-else points="15,18 9,12 15,6"/>
            </svg>
          </button>
        </div>

        <nav class="folder-list">
          <!-- Псевдопапка «Все письма» -->
          <button
            class="folder-item"
            :class="{ active: activeFolderId === null }"
            :title="folderPanelCollapsed ? t('mail.allMail') : ''"
            @click="loadMails(null)"
          >
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" style="flex-shrink:0">
              <path d="M4 4h16c1.1 0 2 .9 2 2v12c0 1.1-.9 2-2 2H4c-1.1 0-2-.9-2-2V6c0-1.1.9-2 2-2z"/>
              <polyline points="22,6 12,13 2,6"/>
            </svg>
            <span v-if="showFolderNames" class="folder-name">{{ t('mail.allMail') }}</span>
            <span v-if="!folderPanelCollapsed && unreadCount" class="badge">{{ unreadCount }}</span>
          </button>

          <!-- Реальные папки из БД -->
          <button
            v-for="folder in folders"
            :key="folder.folder_id"
            class="folder-item"
            :class="{ active: activeFolderId === folder.folder_id }"
            :title="folderPanelCollapsed ? folder.name : ''"
            @click="loadMails(folder.folder_id)"
          >
            <!-- Sent icon for «Отправленные», spam for «Спам», folder for others -->
            <svg v-if="folder.name === 'Отправленные'" width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" style="flex-shrink:0">
              <line x1="22" y1="2" x2="11" y2="13"/><polygon points="22 2 15 22 11 13 2 9 22 2"/>
            </svg>
            <svg v-else-if="folder.name === 'Спам'" width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" style="flex-shrink:0">
              <circle cx="12" cy="12" r="10"/><line x1="12" y1="8" x2="12" y2="12"/><line x1="12" y1="16" x2="12.01" y2="16"/>
            </svg>
            <svg v-else width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" style="flex-shrink:0">
              <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/>
            </svg>

            <span v-if="showFolderNames" class="folder-name">{{ folder.name }}</span>

            <!-- Кнопки управления пользовательскими папками -->
            <span v-if="!folderPanelCollapsed && !folder.is_system" class="folder-actions" @click.stop>
              <button
                class="icon-btn"
                :title="t('common.edit')"
                @click="renamingFolder = folder; renameValue = folder.name"
              >✎</button>
              <button
                class="icon-btn danger"
                :title="t('common.delete')"
                @click="deleteFolder(folder.folder_id)"
              >✕</button>
            </span>
          </button>
        </nav>

        <!-- Форма переименования папки -->
        <div v-if="renamingFolder && !folderPanelCollapsed" class="rename-form">
          <input v-model="renameValue" class="input-sm" :placeholder="t('mail.folderName')" />
          <button class="btn-sm" @click="renameFolder(renamingFolder)">OK</button>
          <button class="btn-sm secondary" @click="renamingFolder = null">✕</button>
        </div>

        <!-- Создание новой папки -->
        <div v-if="showFolderNames" class="new-folder">
          <button v-if="!showFolderInput" class="btn-sm folder-add-btn" :title="t('mail.newFolder')" @click="showFolderInput = true">+</button>
          <template v-else>
            <input
              v-model="newFolderName"
              class="input-sm"
              :placeholder="t('mail.folderName')"
              @keyup.enter="createFolder"
              @keyup.esc="showFolderInput = false; newFolderName = ''"
            />
            <button class="btn-sm" @click="createFolder">OK</button>
            <button class="btn-sm secondary" @click="showFolderInput = false; newFolderName = ''">✕</button>
          </template>
        </div>
      </aside>

      <!-- ── Основная область ────────────────────────────────────────── -->
      <main class="mail-main">

        <!-- Список писем -->
        <div v-if="viewMode === 'list'" class="mail-list-view">
          <div class="mail-list-header">
            <button v-if="isMobile" class="mobile-folder-toggle" @click="toggleFolderPanel" :title="t('mail.folders')">
              <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/>
              </svg>
            </button>
            <h2>{{ activeFolderName }}</h2>
            <button v-if="isMobile" class="mobile-compose-fab" @click="openCompose" :title="t('mail.compose')">
              <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                <path d="M11 4H4a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2v-7"/>
                <path d="M18.5 2.5a2.121 2.121 0 0 1 3 3L12 15l-4 1 1-4 9.5-9.5z"/>
              </svg>
            </button>
          </div>

          <div v-if="mails.length === 0" class="empty-state">
            <div>{{ t('mail.empty') }}</div>
          </div>

          <div
            v-for="mail in mails"
            :key="mail.mail_id"
            class="mail-row"
            :class="{ unread: !mail.is_read }"
            @click="openMail(mail)"
          >
            <div class="mail-row-from">{{ mail.sender_name || mail.sender_email }}</div>
            <div class="mail-row-subject">{{ mail.subject || `(${t('mail.subject').toLowerCase()})` }}</div>
            <div class="mail-row-meta">
              <span v-if="mail.attached_files && mail.attached_files.length" class="attach-marker">{{ t('mail.attachLabel') }}</span>
              {{ formatDate(mail.sent_at) }}
            </div>
          </div>
        </div>

        <!-- Просмотр письма -->
        <div v-else-if="viewMode === 'view'" class="mail-view">
          <div class="mail-view-toolbar">
            <button class="btn-back" @click="viewMode = 'list'">← {{ t('common.back') }}</button>
            <button class="btn-reply" @click="openReply(selectedMail)">↩ {{ t('mail.replyTo') }}</button>
            <div class="move-wrapper">
              <button class="btn-move" @click.stop="toggleMoveMenu">→ {{ t('common.select') }}</button>
              <div v-if="showMoveMenu" class="move-menu" @click.stop>
                <div class="move-menu-title">{{ t('mail.folders') }}</div>
                <button
                  v-for="f in folders.filter(f => f.folder_id !== selectedMail.folder_id)"
                  :key="f.folder_id"
                  class="move-menu-item"
                  @click="moveMailTo(f.folder_id)"
                >
                  {{ f.name }}
                </button>
              </div>
            </div>
            <button class="btn-danger" @click="deleteMail(selectedMail.mail_id)">{{ t('common.delete') }}</button>
          </div>

          <div class="mail-view-header">
            <h2>{{ selectedMail.subject || `(${t('mail.subject').toLowerCase()})` }}</h2>
            <div class="mail-meta-row">
              <span>
                {{ t('mail.from') }}: <b>{{ selectedMail.sender_name }}</b>
                &lt;{{ selectedMail.sender_email }}&gt;
              </span>
              <span>{{ t('mail.to') }}: {{ selectedMail.receiver_email }}</span>
              <span>{{ formatDate(selectedMail.sent_at) }}</span>
            </div>
          </div>

          <div class="mail-view-body">{{ selectedMail.body }}</div>

          <!-- Вложения -->
          <div
            v-if="selectedMail.attached_files && selectedMail.attached_files.length"
            class="mail-attachments"
          >
            <div class="attachments-label">{{ t('mail.attachments') }}:</div>
            <a
              v-for="(file, idx) in selectedMail.attached_files"
              :key="idx"
              class="attachment-chip attachment-download"
              :href="`${getApiBase()}/files/rawdownload?path=${encodeURIComponent(file)}&user_id=${session.userId}`"
              :download="file.split('/').pop()"
              target="_blank"
            >
              <svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" y1="15" x2="12" y2="3"/></svg>
              {{ file.split('/').pop() }}
            </a>
          </div>
        </div>

        <!-- Написание / Ответ -->
        <div v-else-if="viewMode === 'compose' || viewMode === 'reply'" class="compose-view">
          <div class="compose-toolbar">
            <button class="btn-back" @click="viewMode = 'list'">← {{ t('common.cancel') }}</button>
            <span class="compose-title">
              {{ viewMode === 'reply' ? t('mail.replyTo') : t('mail.compose') }}
            </span>
          </div>

          <!-- Цитата оригинального письма (только при ответе) -->
          <div v-if="viewMode === 'reply' && replyTo" class="quoted-message">
            <div class="quoted-header">
              <span class="quoted-tag">{{ t('mail.replyTo') }}</span>
              <span>{{ replyTo.sender_name }} &lt;{{ replyTo.sender_email }}&gt;</span>
              <span>{{ formatDate(replyTo.sent_at) }}</span>
            </div>
            <div class="quoted-body">{{ replyTo.body }}</div>
          </div>

          <!-- Поля формы -->
          <div class="compose-fields">
            <div class="field-row">
              <label>{{ t('mail.to') }}</label>
              <input
                v-model="compose.to"
                class="field-input"
                :placeholder="t('mail.toPlaceholder')"
                type="email"
              />
            </div>
            <div class="field-row">
              <label>{{ t('mail.subject') }}</label>
              <input
                v-model="compose.subject"
                class="field-input"
                :placeholder="t('mail.subjectPlaceholder')"
              />
            </div>
            <div class="field-row stretch">
              <label>{{ t('mail.body') }}</label>
              <textarea
                v-model="compose.body"
                class="field-textarea"
                rows="10"
                :placeholder="t('mail.bodyPlaceholder')"
              />
            </div>

            <!-- Подпись -->
            <div class="signature-section">
              <div class="signature-divider" />
              <div class="field-row stretch">
                <label>{{ t('mail.signature') }}</label>
                <textarea
                  v-model="compose.signature"
                  class="field-textarea signature-area"
                  rows="3"
                  :placeholder="t('mail.signaturePlaceholder')"
                />
              </div>
            </div>

            <!-- Зона прикрепления файлов -->
            <div class="field-row">
              <label>{{ t('mail.attachments') }}</label>
              <div
                class="drop-zone"
                :class="{ 'drag-over': isDragOver }"
                @dragover.prevent="isDragOver = true"
                @dragleave.prevent="isDragOver = false"
                @drop.prevent="handleDrop"
                @click="triggerFileInput"
              >
                <span v-if="compose.attachedFiles.length === 0" class="drop-hint">
                  {{ t('files.dropZone') }}
                </span>
                <div v-else class="file-chips">
                  <span
                    v-for="(file, idx) in compose.attachedFiles"
                    :key="idx"
                    class="file-chip"
                  >
                    {{ file.name }}
                    <button class="chip-remove" @click.stop="removeFile(idx)">✕</button>
                  </span>
                </div>
              </div>
              <input
                ref="fileInputRef"
                type="file"
                multiple
                class="hidden-input"
                @change="handleFileSelect"
              />
            </div>

            <div class="compose-actions">
              <button class="btn-send" @click="sendMail">{{ t('mail.send') }}</button>
            </div>
          </div>
        </div>

      </main>
    </div>

    <!-- Toast-уведомление -->
    <transition name="toast-slide">
      <div v-if="toast.show" class="toast" :class="toast.type">
        {{ toast.message }}
      </div>
    </transition>
  </div>
</template>

<style scoped>
/* ── Корневой макет ── */
.page-layout {
  display: flex;
  height: 100vh;
  height: 100dvh;
  overflow: hidden;
  background: var(--bg, #181825);
  color: var(--text, #cdd6f4);
}

.mail-layout {
  display: flex;
  flex: 1;
  overflow: hidden;
}

/* ═══════════════════════════════════════════════════════════
   Панель папок
   ═══════════════════════════════════════════════════════════ */
.folders-panel {
  width: 240px;
  min-width: 240px;
  background: var(--surface, #1e1e2e);
  border-right: 1px solid var(--border, #2a2a3d);
  display: flex;
  flex-direction: column;
  overflow: hidden;
  transition: width 0.2s ease, min-width 0.2s ease;
}

.folders-panel.collapsed {
  width: 56px;
  min-width: 56px;
}

.panel-header {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 12px 10px;
  flex-shrink: 0;
  border-bottom: 1px solid var(--border, #2a2a3d);
}

.compose-btn {
  flex: 1;
  background: var(--accent, #7c6af7);
  color: #fff;
  border: none;
  border-radius: 8px;
  padding: 8px 12px;
  cursor: pointer;
  font-weight: 600;
  font-size: 0.875rem;
  transition: opacity 0.15s;
  white-space: nowrap;
  overflow: hidden;
}
.compose-btn:hover { opacity: 0.88; }

.compose-btn-icon {
  flex: none;
  width: 36px;
  height: 36px;
  padding: 0;
  display: flex;
  align-items: center;
  justify-content: center;
}

.panel-toggle {
  display: flex;
  align-items: center;
  justify-content: center;
  width: 26px;
  height: 26px;
  flex-shrink: 0;
  border: none;
  border-radius: 6px;
  background: transparent;
  color: var(--text-muted, #6e738d);
  cursor: pointer;
  transition: background 0.15s, color 0.15s;
}
.panel-toggle:hover {
  background: rgba(255,255,255,0.08);
  color: var(--text, #cdd6f4);
}

.folders-panel.collapsed .panel-header {
  justify-content: center;
}

.folders-panel.collapsed .compose-btn-icon {
  display: none;
}

.folder-list {
  display: flex;
  flex-direction: column;
  gap: 2px;
  flex: 1;
  padding: 8px;
  overflow-y: auto;
}

.folder-item {
  display: flex;
  align-items: center;
  gap: 7px;
  padding: 8px 10px;
  border-radius: 7px;
  border: none;
  background: transparent;
  color: var(--text, #cdd6f4);
  cursor: pointer;
  font-size: 0.875rem;
  width: 100%;
  text-align: left;
  overflow: hidden;
  transition: background 0.15s;
}

.folders-panel.collapsed .folder-item {
  justify-content: center;
  padding: 8px 0;
  gap: 0;
}

.folder-item:hover  { background: rgba(255, 255, 255, 0.06); }
.folder-item.active {
  background: rgba(124, 106, 247, 0.22);
  color: var(--accent, #7c6af7);
  font-weight: 600;
}

.folder-name { flex: 1; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }

.folder-actions {
  display: flex;
  gap: 3px;
  margin-left: auto;
  flex-shrink: 0;
}

.badge {
  background: var(--accent, #7c6af7);
  color: #fff;
  border-radius: 10px;
  padding: 1px 7px;
  font-size: 0.7rem;
  font-weight: 700;
  flex-shrink: 0;
}

.icon-btn {
  background: none;
  border: none;
  cursor: pointer;
  padding: 2px 3px;
  font-size: 0.78rem;
  opacity: 0.55;
  border-radius: 4px;
  transition: opacity 0.15s;
}
.icon-btn:hover        { opacity: 1; }
.icon-btn.danger:hover { color: #f38ba8; opacity: 1; }

.rename-form,
.new-folder {
  display: flex;
  flex-wrap: wrap;
  gap: 5px;
  padding: 6px 10px 10px;
}

.input-sm {
  flex: 1;
  min-width: 0;
  padding: 6px 9px;
  border-radius: 6px;
  border: 1px solid var(--border, #2a2a3d);
  background: var(--bg, #181825);
  color: var(--text, #cdd6f4);
  font-size: 0.8rem;
  outline: none;
}
.input-sm:focus { border-color: var(--accent, #7c6af7); }

.btn-sm {
  padding: 6px 10px;
  border: none;
  border-radius: 6px;
  background: var(--accent, #7c6af7);
  color: #fff;
  cursor: pointer;
  font-size: 0.8rem;
  font-weight: 600;
  flex-shrink: 0;
  transition: opacity 0.15s;
}
.btn-sm:hover           { opacity: 0.85; }
.btn-sm.secondary       { background: var(--border, #2a2a3d); color: var(--text, #cdd6f4); }

/* ═══════════════════════════════════════════════════════════
   Основная область
   ═══════════════════════════════════════════════════════════ */
.mail-main {
  flex: 1;
  overflow-y: auto;
  background: var(--bg, #181825);
}

/* ── Список писем ── */
.mail-list-view {
  display: flex;
  flex-direction: column;
  height: 100%;
}

.mail-list-header {
  padding: 20px 26px 14px;
  border-bottom: 1px solid var(--border, #2a2a3d);
  flex-shrink: 0;
}
.mail-list-header h2 { margin: 0; font-size: 1.2rem; font-weight: 600; }

.empty-state {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 10px;
  padding: 80px 40px;
  color: var(--text-muted, #888);
  font-size: 0.95rem;
}
.empty-icon { display: none; }

.mail-row {
  display: grid;
  grid-template-columns: 190px 1fr auto;
  gap: 14px;
  align-items: center;
  padding: 13px 26px;
  border-bottom: 1px solid var(--border, #2a2a3d);
  cursor: pointer;
  transition: background 0.12s;
  user-select: none;
}
.mail-row:hover { background: rgba(255, 255, 255, 0.04); }

.mail-row.unread .mail-row-from,
.mail-row.unread .mail-row-subject { font-weight: 700; }

.mail-row-from {
  font-size: 0.875rem;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}
.mail-row-subject {
  font-size: 0.875rem;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
  color: var(--text-muted, #aaa);
}
.mail-row.unread .mail-row-subject { color: var(--text, #cdd6f4); }

.mail-row-meta {
  font-size: 0.75rem;
  color: var(--text-muted, #888);
  white-space: nowrap;
  display: flex;
  align-items: center;
  gap: 5px;
}
.attach-icon { font-size: 0.8rem; }  /* unused, kept for compat */

/* ── Просмотр письма ── */
.mail-view {
  padding: 26px 30px;
  max-width: 860px;
}

.mail-view-toolbar {
  display: flex;
  gap: 10px;
  margin-bottom: 22px;
}

.btn-back {
  padding: 7px 16px;
  border: 1px solid var(--border, #2a2a3d);
  border-radius: 7px;
  background: transparent;
  color: var(--text, #cdd6f4);
  cursor: pointer;
  font-size: 0.875rem;
  transition: background 0.15s;
}
.btn-back:hover { background: rgba(255, 255, 255, 0.06); }

.btn-reply {
  padding: 7px 16px;
  border: none;
  border-radius: 7px;
  background: var(--accent, #7c6af7);
  color: #fff;
  cursor: pointer;
  font-weight: 600;
  font-size: 0.875rem;
  transition: opacity 0.15s;
}
.btn-reply:hover { opacity: 0.85; }

.btn-danger {
  padding: 7px 16px;
  border: none;
  border-radius: 7px;
  background: rgba(243, 139, 168, 0.2);
  color: #f38ba8;
  cursor: pointer;
  font-size: 0.875rem;
  transition: background 0.15s;
}
.btn-danger:hover { background: rgba(243, 139, 168, 0.35); }

.move-wrapper {
  position: relative;
  display: inline-block;
}

.btn-move {
  padding: 7px 16px;
  border: 1px solid var(--border, #2a2a3d);
  border-radius: 7px;
  background: transparent;
  color: var(--text, #cdd6f4);
  cursor: pointer;
  font-size: 0.875rem;
  transition: background 0.15s;
}
.btn-move:hover { background: rgba(255, 255, 255, 0.06); }

.move-menu {
  position: absolute;
  top: calc(100% + 6px);
  left: 0;
  min-width: 220px;
  max-height: 280px;
  overflow-y: auto;
  background: var(--panel, #1e1e2e);
  border: 1px solid var(--border, #2a2a3d);
  border-radius: 8px;
  box-shadow: 0 8px 24px rgba(0, 0, 0, 0.35);
  padding: 6px;
  z-index: 30;
}
.move-menu-title {
  font-size: 0.72rem;
  color: var(--text-muted, #7c7c9a);
  padding: 4px 8px 6px;
  text-transform: uppercase;
  letter-spacing: 0.5px;
}
.move-menu-item {
  display: block;
  width: 100%;
  text-align: left;
  padding: 7px 10px;
  border: none;
  border-radius: 6px;
  background: transparent;
  color: var(--text, #cdd6f4);
  cursor: pointer;
  font-size: 0.88rem;
}
.move-menu-item:hover { background: rgba(255, 255, 255, 0.08); }

.mail-view-header { margin-bottom: 20px; }
.mail-view-header h2 {
  margin: 0 0 10px;
  font-size: 1.3rem;
  font-weight: 600;
  line-height: 1.3;
}

.mail-meta-row {
  display: flex;
  flex-wrap: wrap;
  gap: 16px;
  font-size: 0.83rem;
  color: var(--text-muted, #888);
  padding: 10px 14px;
  background: var(--surface, #1e1e2e);
  border-radius: 8px;
}

.mail-view-body {
  background: var(--surface, #1e1e2e);
  border-radius: 10px;
  padding: 22px 24px;
  white-space: pre-wrap;
  line-height: 1.7;
  font-size: 0.925rem;
}

.mail-attachments {
  margin-top: 18px;
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
  align-items: center;
}
.attachments-label {
  font-size: 0.83rem;
  color: var(--text-muted, #888);
  width: 100%;
  margin-bottom: 4px;
}
.attachment-chip {
  background: var(--surface, #1e1e2e);
  border: 1px solid var(--border, #2a2a3d);
  border-radius: 20px;
  padding: 5px 14px;
  font-size: 0.8rem;
}
.attachment-download {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  color: var(--accent, #7c3aed);
  text-decoration: none;
  cursor: pointer;
  transition: opacity 0.15s;
}
.attachment-download:hover {
  opacity: 0.8;
}

/* ═══════════════════════════════════════════════════════════
   Форма написания / ответа
   ═══════════════════════════════════════════════════════════ */
.compose-view {
  padding: 26px 30px;
  max-width: 820px;
}

.compose-toolbar {
  display: flex;
  align-items: center;
  gap: 16px;
  margin-bottom: 22px;
}
.compose-title {
  font-size: 1.1rem;
  font-weight: 600;
}

/* Цитата оригинального письма */
.quoted-message {
  background: var(--surface, #1e1e2e);
  border-left: 3px solid var(--accent, #7c6af7);
  border-radius: 0 10px 10px 0;
  padding: 14px 18px;
  margin-bottom: 22px;
  max-height: 190px;
  overflow-y: auto;
}
.quoted-header {
  display: flex;
  flex-wrap: wrap;
  gap: 10px;
  font-size: 0.78rem;
  color: var(--text-muted, #888);
  margin-bottom: 10px;
  align-items: center;
}
.quoted-tag {
  background: rgba(124, 106, 247, 0.2);
  color: var(--accent, #7c6af7);
  border-radius: 4px;
  padding: 1px 8px;
  font-weight: 600;
  font-size: 0.72rem;
  letter-spacing: 0.02em;
}
.quoted-body {
  font-size: 0.875rem;
  white-space: pre-wrap;
  line-height: 1.55;
  color: var(--text, #cdd6f4);
  opacity: 0.7;
}

/* Поля формы */
.compose-fields {
  display: flex;
  flex-direction: column;
  gap: 14px;
}

.field-row {
  display: grid;
  grid-template-columns: 60px 1fr;
  gap: 12px;
  align-items: start;
}
.field-row.stretch { align-items: stretch; }

.field-row label {
  padding-top: 9px;
  font-size: 0.83rem;
  color: var(--text-muted, #888);
  white-space: nowrap;
}

.field-input {
  padding: 9px 13px;
  border: 1px solid var(--border, #2a2a3d);
  border-radius: 7px;
  background: var(--surface, #1e1e2e);
  color: var(--text, #cdd6f4);
  font-size: 0.9rem;
  outline: none;
  transition: border-color 0.15s;
}
.field-input:focus { border-color: var(--accent, #7c6af7); }

.field-textarea {
  padding: 10px 13px;
  border: 1px solid var(--border, #2a2a3d);
  border-radius: 7px;
  background: var(--surface, #1e1e2e);
  color: var(--text, #cdd6f4);
  font-size: 0.9rem;
  resize: vertical;
  font-family: inherit;
  line-height: 1.6;
  outline: none;
  transition: border-color 0.15s;
}
.field-textarea:focus { border-color: var(--accent, #7c6af7); }

/* Зона перетаскивания */
.drop-zone {
  padding: 16px 18px;
  border: 2px dashed var(--border, #2a2a3d);
  border-radius: 9px;
  cursor: pointer;
  transition: border-color 0.2s, background 0.2s;
  min-height: 62px;
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
  align-items: center;
}
.drop-zone:hover,
.drop-zone.drag-over {
  border-color: var(--accent, #7c6af7);
  background: rgba(124, 106, 247, 0.07);
}

.drop-hint {
  font-size: 0.85rem;
  color: var(--text-muted, #888);
}

.file-chips {
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
}

.file-chip {
  display: flex;
  align-items: center;
  gap: 6px;
  background: rgba(124, 106, 247, 0.15);
  border: 1px solid rgba(124, 106, 247, 0.45);
  border-radius: 20px;
  padding: 5px 12px;
  font-size: 0.8rem;
  color: var(--text, #cdd6f4);
}

.chip-remove {
  background: none;
  border: none;
  cursor: pointer;
  color: inherit;
  padding: 0;
  font-size: 0.75rem;
  opacity: 0.6;
  line-height: 1;
  transition: opacity 0.15s;
}
.chip-remove:hover { opacity: 1; }

.hidden-input { display: none; }

/* Подпись */
.signature-section {
  border-top: 1px solid var(--border, #2a2a3d);
  padding-top: 10px;
}

.signature-divider { display: none; }

.signature-area {
  font-size: 0.85rem;
  color: var(--text-muted, #aaa);
  resize: vertical;
}

/* Кнопка добавления папки */
.folder-add-btn {
  align-self: flex-start;
  padding: 4px 10px;
}

/* Маркер вложения в строке письма */
.attach-marker {
  font-size: 0.7rem;
  color: var(--text-muted, #888);
  border: 1px solid currentColor;
  border-radius: 3px;
  padding: 0 3px;
}

.compose-actions {
  display: flex;
  justify-content: flex-end;
  margin-top: 6px;
}

.btn-send {
  padding: 10px 28px;
  background: var(--accent, #7c6af7);
  color: #fff;
  border: none;
  border-radius: 8px;
  cursor: pointer;
  font-weight: 600;
  font-size: 0.95rem;
  transition: opacity 0.15s;
}
.btn-send:hover { opacity: 0.88; }

/* ═══════════════════════════════════════════════════════════
   Toast
   ═══════════════════════════════════════════════════════════ */
.toast {
  position: fixed;
  bottom: 24px;
  right: 24px;
  padding: 12px 22px;
  border-radius: 9px;
  font-size: 0.9rem;
  font-weight: 500;
  z-index: 1000;
  background: #a6e3a1;
  color: #1e1e2e;
  box-shadow: 0 4px 20px rgba(0, 0, 0, 0.35);
}
.toast.error { background: #f38ba8; }

/* ═══════════════════════════════════════════════════════════
   МОБАЙЛ (≤ 768px)
   ═══════════════════════════════════════════════════════════ */
@media (max-width: 768px) {
  .page-layout { position: relative; }

  /* Папки — скрыты по умолчанию, выезжают как оверлей */
  .folders-panel {
    position: fixed;
    left: 0; top: 0; bottom: 0;
    z-index: 300;
    width: 280px;
    min-width: 280px;
    /* Светлее чем основной фон, чтобы оверлей был читаем */
    background: var(--surface-alt, #252535);
    transform: translateX(-100%);
    transition: transform 0.25s ease;
    box-shadow: 4px 0 24px rgba(0,0,0,0.35);
    /* Панель скроллируема целиком — new-folder всегда виден */
    overflow-y: auto;
    overflow-x: hidden;
  }

  .folders-panel.mobile-open {
    transform: translateX(0);
  }

  /* folder-list не занимает всё — оставляет место new-folder */
  .folder-list {
    flex: 0 1 auto;
    overflow-y: visible;
  }

  /* new-folder всегда виден, не сжимается */
  .new-folder {
    flex-shrink: 0;
  }

  /* Шапка папок — ниже системной строки */
  .panel-header {
    padding-top: 16px;
  }

  /* Кнопку collapse в панели на мобиле скрываем — не нужна */
  .panel-toggle { display: none; }

  /* Бэкдроп под панелью папок */
  .mobile-backdrop {
    position: fixed;
    inset: 0;
    background: rgba(0,0,0,0.5);
    z-index: 299;
  }

  /* Основная область всегда 100% ширины */
  .mail-main { width: 100%; }

  /* Хедер списка писем: flex-row с кнопками по краям */
  .mail-list-header {
    display: flex;
    align-items: center;
    gap: 10px;
    padding: 0 16px;
    height: 56px;
  }

  .mail-list-header h2 {
    flex: 1;
    font-size: 1rem;
  }

  /* Кнопка открытия папок (слева в хедере) */
  .mobile-folder-toggle {
    width: 36px;
    height: 36px;
    border: none;
    border-radius: 8px;
    background: var(--surface-alt, #21253a);
    color: var(--text-muted, #6e738d);
    display: flex;
    align-items: center;
    justify-content: center;
    cursor: pointer;
    flex-shrink: 0;
  }

  /* Кнопка «Написать» (справа в хедере) */
  .mobile-compose-fab {
    width: 36px;
    height: 36px;
    border: none;
    border-radius: 8px;
    background: var(--accent, #7c6af7);
    color: #fff;
    display: flex;
    align-items: center;
    justify-content: center;
    cursor: pointer;
    flex-shrink: 0;
  }

  /* Строка письма */
  .mail-row {
    display: flex;
    flex-wrap: wrap;
    gap: 2px 8px;
    padding: 10px 16px;
  }
  .mail-row-from    { font-size: 0.8rem; font-weight: 600; flex: 0 0 100%; }
  .mail-row-subject { flex: 1; min-width: 0; font-size: 0.8rem; }
  .mail-row-meta    { flex-shrink: 0; font-size: 0.7rem; }

  /* Просмотр письма и форма */
  .mail-view,
  .compose-view { padding: 16px; max-width: 100%; box-sizing: border-box; }

  /* Тулбар «← Отмена» */
  .compose-toolbar { padding-left: 16px; }

  .field-row {
    grid-template-columns: 1fr;
  }
  .field-row label { padding-top: 0; font-size: 0.8rem; }

  /* Скрываем зону drag-n-drop на мобиле — только кнопка выбора */
  .drop-zone { min-height: 48px; padding: 12px; }
}

.toast-slide-enter-active,
.toast-slide-leave-active { transition: all 0.3s ease; }
.toast-slide-enter-from,
.toast-slide-leave-to    { opacity: 0; transform: translateY(10px); }
</style>
