<template>
  <div class="mail-layout">

    <!-- ── Боковая панель ──────────────────────────────────────────────── -->
    <aside class="mail-sidebar">
      <button class="compose-btn" @click="openCompose">
        <svg width="16" height="16" viewBox="0 0 24 24" fill="none"
             stroke="currentColor" stroke-width="2.2">
          <path d="M12 5H5a2 2 0 0 0-2 2v12a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-7"/>
          <path d="M18.375 2.625a2.121 2.121 0 0 1 3 3L12 15l-4 1 1-4Z"/>
        </svg>
        Написать письмо
      </button>

      <nav class="folder-nav">
        <div
          v-for="folder in folders"
          :key="folder.folder_id"
          class="folder-item"
          :class="{ active: activeFolderId === folder.folder_id }"
          @click="selectFolder(folder)"
        >
          <span class="folder-icon">
            <svg v-if="folder.name === 'Все письма'" width="14" height="14"
                 viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2">
              <path d="M4 4h16c1.1 0 2 .9 2 2v12c0 1.1-.9 2-2 2H4c-1.1 0-2-.9-2-2V6c0-1.1.9-2 2-2z"/>
              <polyline points="22,6 12,13 2,6"/>
            </svg>
            <svg v-else-if="folder.name === 'Спам'" width="14" height="14"
                 viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2">
              <circle cx="12" cy="12" r="10"/>
              <line x1="4.93" y1="4.93" x2="19.07" y2="19.07"/>
            </svg>
            <svg v-else width="14" height="14" viewBox="0 0 24 24" fill="none"
                 stroke="currentColor" stroke-width="2">
              <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/>
            </svg>
          </span>
          <span class="folder-name">{{ folder.name }}</span>
          <div v-if="!folder.is_system" class="folder-actions">
            <button class="icon-btn" title="Переименовать"
                    @click.stop="startRename(folder)">
              <svg width="11" height="11" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2.2">
                <path d="M11 4H4a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2v-7"/>
                <path d="M18.5 2.5a2.121 2.121 0 0 1 3 3L12 15l-4 1 1-4Z"/>
              </svg>
            </button>
            <button class="icon-btn danger" title="Удалить папку"
                    @click.stop="deleteFolder(folder.folder_id)">
              <svg width="11" height="11" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2.2">
                <polyline points="3 6 5 6 21 6"/>
                <path d="M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6"/>
                <path d="M10 11v6M14 11v6"/>
              </svg>
            </button>
          </div>
        </div>
      </nav>

      <button class="new-folder-btn" @click="showNewFolderInput = true">
        <svg width="13" height="13" viewBox="0 0 24 24" fill="none"
             stroke="currentColor" stroke-width="2.2">
          <line x1="12" y1="5" x2="12" y2="19"/>
          <line x1="5" y1="12" x2="19" y2="12"/>
        </svg>
        Новая папка
      </button>

      <!-- Форма создания папки -->
      <div v-if="showNewFolderInput" class="new-folder-form">
        <input
          ref="newFolderInputRef"
          v-model="newFolderName"
          class="folder-input"
          placeholder="Название папки"
          @keyup.enter="createFolder"
          @keyup.escape="cancelNewFolder"
        />
        <div class="folder-input-actions">
          <button class="btn-sm btn-primary" @click="createFolder">Создать</button>
          <button class="btn-sm" @click="cancelNewFolder">Отмена</button>
        </div>
      </div>

      <!-- Форма переименования папки -->
      <div v-if="renamingFolder" class="new-folder-form">
        <input
          v-model="renamingFolder.newName"
          class="folder-input"
          placeholder="Новое название"
          @keyup.enter="confirmRename"
          @keyup.escape="renamingFolder = null"
        />
        <div class="folder-input-actions">
          <button class="btn-sm btn-primary" @click="confirmRename">Сохранить</button>
          <button class="btn-sm" @click="renamingFolder = null">Отмена</button>
        </div>
      </div>
    </aside>

    <!-- ── Основная область ─────────────────────────────────────────────── -->
    <main class="mail-main">

      <!-- Форма написания письма -->
      <div v-if="view === 'compose'" class="compose-panel">
        <div class="panel-header">
          <h2>Новое письмо</h2>
          <button class="icon-btn" title="Закрыть" @click="closeCompose">
            <svg width="18" height="18" viewBox="0 0 24 24" fill="none"
                 stroke="currentColor" stroke-width="2.2">
              <line x1="18" y1="6" x2="6" y2="18"/>
              <line x1="6" y1="6" x2="18" y2="18"/>
            </svg>
          </button>
        </div>

        <div class="compose-form">
          <div class="form-field">
            <label class="field-label">Кому</label>
            <input
              v-model="compose.receiverEmail"
              class="field-input"
              type="email"
              placeholder="email@example.com"
            />
          </div>

          <div class="form-field">
            <label class="field-label">Тема</label>
            <input
              v-model="compose.subject"
              class="field-input"
              type="text"
              placeholder="Тема письма"
            />
          </div>

          <div class="form-field">
            <label class="field-label">Прикрепить файл</label>
            <input
              v-model="compose.attachedFile"
              class="field-input"
              type="text"
              placeholder="Путь к файлу (необязательно)"
            />
          </div>

          <div class="form-field grow">
            <label class="field-label">Текст письма</label>
            <textarea
              v-model="compose.body"
              class="field-textarea"
              placeholder="Введите текст письма..."
            />
          </div>

          <div class="compose-signature">
            <span class="signature-label">С уважением,</span>
            <span class="signature-value">{{ signatureLine }}</span>
          </div>

          <div class="compose-actions">
            <button class="btn btn-primary" :disabled="isSending" @click="sendMail">
              <svg v-if="!isSending" width="15" height="15" viewBox="0 0 24 24"
                   fill="none" stroke="currentColor" stroke-width="2.2">
                <line x1="22" y1="2" x2="11" y2="13"/>
                <polygon points="22 2 15 22 11 13 2 9 22 2"/>
              </svg>
              <span>{{ isSending ? 'Отправка...' : 'Отправить' }}</span>
            </button>
            <button class="btn" @click="closeCompose">Отмена</button>
          </div>
        </div>
      </div>

      <!-- Открытое письмо -->
      <div v-else-if="view === 'read' && openedMail" class="mail-reader">
        <div class="panel-header">
          <button class="back-btn" @click="closeReader">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none"
                 stroke="currentColor" stroke-width="2.2">
              <line x1="19" y1="12" x2="5" y2="12"/>
              <polyline points="12 19 5 12 12 5"/>
            </svg>
            Назад
          </button>
          <div class="reader-actions">
            <select class="move-select" @change="moveMailToFolder($event, openedMail.mail_id)">
              <option value="">Переместить в...</option>
              <option v-for="f in folders" :key="f.folder_id" :value="f.folder_id">
                {{ f.name }}
              </option>
            </select>
            <button class="icon-btn danger" title="Удалить"
                    @click="deleteMail(openedMail.mail_id)">
              <svg width="15" height="15" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2.2">
                <polyline points="3 6 5 6 21 6"/>
                <path d="M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6"/>
                <path d="M10 11v6M14 11v6"/>
              </svg>
            </button>
          </div>
        </div>

        <div class="reader-content">
          <h1 class="reader-subject">{{ openedMail.subject || '(без темы)' }}</h1>
          <div class="reader-meta">
            <span><strong>От:</strong> {{ openedMail.sender_name || openedMail.sender_email }}</span>
            <span class="meta-sep">·</span>
            <span>{{ openedMail.sender_email }}</span>
            <span class="meta-sep">·</span>
            <span>{{ formatDate(openedMail.sent_at) }}</span>
          </div>
          <div v-if="openedMail.attached_file" class="reader-attachment">
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none"
                 stroke="currentColor" stroke-width="2">
              <path d="M21.44 11.05l-9.19 9.19a6 6 0 0 1-8.49-8.49l9.19-9.19
                       a4 4 0 0 1 5.66 5.66l-9.2 9.19a2 2 0 0 1-2.83-2.83l8.49-8.48"/>
            </svg>
            {{ openedMail.attached_file }}
          </div>
          <div class="reader-body">{{ openedMail.body }}</div>
        </div>
      </div>

      <!-- Список писем -->
      <div v-else class="mail-list-panel">
        <div class="list-header">
          <h2>{{ activeFolderName }}</h2>
          <span class="mail-count">{{ mails.length }} {{ mailWord(mails.length) }}</span>
        </div>

        <div v-if="isLoading" class="state-placeholder">
          <span>Загрузка...</span>
        </div>

        <div v-else-if="mails.length === 0" class="state-placeholder">
          <svg width="40" height="40" viewBox="0 0 24 24" fill="none"
               stroke="currentColor" stroke-width="1.3" opacity="0.3">
            <path d="M4 4h16c1.1 0 2 .9 2 2v12c0 1.1-.9 2-2 2H4c-1.1 0-2-.9-2-2V6c0-1.1.9-2 2-2z"/>
            <polyline points="22,6 12,13 2,6"/>
          </svg>
          <span>Нет писем</span>
        </div>

        <div v-else class="mail-list">
          <div
            v-for="mail in mails"
            :key="mail.mail_id"
            class="mail-row"
            :class="{ unread: !mail.is_read }"
            @click="openMail(mail)"
          >
            <div class="mail-row-left">
              <span class="unread-dot" v-if="!mail.is_read" />
              <span class="mail-sender">
                {{ mail.sender_name || mail.sender_email }}
              </span>
            </div>
            <div class="mail-row-center">
              <span class="mail-subject">{{ mail.subject || '(без темы)' }}</span>
              <span class="mail-preview">{{ truncate(mail.body, 80) }}</span>
            </div>
            <div class="mail-row-right">
              <span class="mail-date">{{ formatDateShort(mail.sent_at) }}</span>
              <button class="icon-btn danger delete-btn"
                      title="Удалить"
                      @click.stop="deleteMail(mail.mail_id)">
                <svg width="13" height="13" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="2.2">
                  <polyline points="3 6 5 6 21 6"/>
                  <path d="M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6"/>
                  <path d="M10 11v6M14 11v6"/>
                </svg>
              </button>
            </div>
          </div>
        </div>
      </div>

    </main>

    <!-- ── Toast-уведомления ───────────────────────────────────────────── -->
    <div class="toast-container">
      <div
        v-for="toast in toasts"
        :key="toast.id"
        class="toast"
        :class="toast.type"
      >
        {{ toast.message }}
      </div>
    </div>

  </div>
</template>

<script>
import { ref, computed, onMounted, nextTick } from 'vue'
import { useSessionStore } from '../stores/session.js'

const apiBase = 'http://localhost:50501/api/v1'

export default {
  name: 'MailView',

  setup() {
    const session = useSessionStore()

    // ── State ────────────────────────────────────────────────────────────

    const folders      = ref([])
    const mails        = ref([])
    const activeFolderId = ref(0)
    const isLoading    = ref(false)
    const isSending    = ref(false)
    const view         = ref('list')   // 'list' | 'compose' | 'read'
    const openedMail   = ref(null)
    const toasts       = ref([])

    // Форма создания папки
    const showNewFolderInput = ref(false)
    const newFolderName      = ref('')
    const newFolderInputRef  = ref(null)

    // Форма переименования
    const renamingFolder = ref(null)   // { folder_id, newName }

    // Форма написания письма
    const compose = ref({
      receiverEmail: '',
      subject: '',
      attachedFile: '',
      body: '',
    })

    // ── Вычисляемые значения ─────────────────────────────────────────────

    const activeFolderName = computed(() => {
      const found = folders.value.find(f => f.folder_id === activeFolderId.value)
      return found ? found.name : 'Письма'
    })

    const signatureLine = computed(() => {
      const name  = session.userName  || ''
      const email = session.userEmail || ''
      return `${name}${email ? ' <' + email + '>' : ''}`
    })

    // ── Toast ────────────────────────────────────────────────────────────

    let toastCounter = 0

    function showToast(message, type = 'info') {
      const id = ++toastCounter
      toasts.value.push({ id, message, type })
      setTimeout(() => {
        toasts.value = toasts.value.filter(t => t.id !== id)
      }, 3500)
    }

    // ── Загрузка данных ──────────────────────────────────────────────────

    async function loadFolders() {
      const userId = session.userId
      if (!userId) { return }

      try {
        const response = await fetch(
          `${apiBase}/mail/folders?user_id=${userId}`)
        const data = await response.json()
        if (!response.ok) { throw new Error(data.error || 'Ошибка загрузки папок') }
        folders.value = data.folders || []

        // Выбираем первую папку по умолчанию
        if (folders.value.length > 0 && activeFolderId.value === 0) {
          activeFolderId.value = folders.value[0].folder_id
          await loadMails()
        }
      } catch (error) {
        showToast('Ошибка загрузки папок: ' + error.message, 'error')
      }
    }

    async function loadMails() {
      const userId = session.userId
      if (!userId) { return }

      isLoading.value = true
      try {
        const folderParam = activeFolderId.value > 0
          ? `&folder_id=${activeFolderId.value}`
          : ''
        const response = await fetch(
          `${apiBase}/mail/list?user_id=${userId}${folderParam}&limit=100`)
        const data = await response.json()
        if (!response.ok) { throw new Error(data.error || 'Ошибка загрузки писем') }
        mails.value = data.mails || []
      } catch (error) {
        showToast('Ошибка загрузки писем: ' + error.message, 'error')
      } finally {
        isLoading.value = false
      }
    }

    // ── Выбор папки ──────────────────────────────────────────────────────

    async function selectFolder(folder) {
      activeFolderId.value = folder.folder_id
      view.value = 'list'
      openedMail.value = null
      await loadMails()
    }

    // ── Открытие / закрытие письма ───────────────────────────────────────

    async function openMail(mail) {
      openedMail.value = mail
      view.value = 'read'

      if (!mail.is_read) {
        try {
          await fetch(`${apiBase}/mail/read`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ mail_id: mail.mail_id }),
          })
          mail.is_read = true
        } catch (_) {
          // Не критично, если не удалось отметить
        }
      }
    }

    function closeReader() {
      view.value = 'list'
      openedMail.value = null
    }

    // ── Удаление письма ──────────────────────────────────────────────────

    async function deleteMail(mailId) {
      try {
        const response = await fetch(
          `${apiBase}/mail/delete?mail_id=${mailId}`,
          { method: 'DELETE' })
        const data = await response.json()
        if (!response.ok) { throw new Error(data.error || 'Ошибка удаления') }

        mails.value = mails.value.filter(m => m.mail_id !== mailId)
        if (openedMail.value && openedMail.value.mail_id === mailId) {
          closeReader()
        }
        showToast('Письмо удалено', 'success')
      } catch (error) {
        showToast('Ошибка удаления: ' + error.message, 'error')
      }
    }

    // ── Перемещение письма ────────────────────────────────────────────────

    async function moveMailToFolder(event, mailId) {
      const folderId = parseInt(event.target.value)
      if (!folderId) { return }
      event.target.value = ''

      try {
        const response = await fetch(`${apiBase}/mail/move`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ mail_id: mailId, folder_id: folderId }),
        })
        const data = await response.json()
        if (!response.ok) { throw new Error(data.error || 'Ошибка перемещения') }

        await loadMails()
        closeReader()
        showToast('Письмо перемещено', 'success')
      } catch (error) {
        showToast('Ошибка перемещения: ' + error.message, 'error')
      }
    }

    // ── Отправка письма ───────────────────────────────────────────────────

    function openCompose() {
      compose.value = { receiverEmail: '', subject: '', attachedFile: '', body: '' }
      view.value = 'compose'
    }

    function closeCompose() {
      view.value = 'list'
    }

    async function sendMail() {
      if (!compose.value.receiverEmail.trim()) {
        showToast('Укажите получателя', 'error')
        return
      }

      isSending.value = true
      try {
        const payload = {
          sender_id:      session.userId   || 0,
          sender_email:   session.userEmail || '',
          sender_name:    session.userName  || '',
          receiver_email: compose.value.receiverEmail.trim(),
          receiver_id:    0,   // будет разрешён на сервере по email, если это сотрудник
          subject:        compose.value.subject.trim(),
          body:           compose.value.body + '\n\nС уважением,\n' + signatureLine.value,
          attached_file:  compose.value.attachedFile.trim(),
        }

        const response = await fetch(`${apiBase}/mail/send`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(payload),
        })
        const data = await response.json()
        if (!response.ok) { throw new Error(data.error || 'Ошибка отправки') }

        showToast('Письмо отправлено', 'success')
        closeCompose()
      } catch (error) {
        showToast('Ошибка отправки: ' + error.message, 'error')
      } finally {
        isSending.value = false
      }
    }

    // ── Управление папками ────────────────────────────────────────────────

    async function createFolder() {
      const name = newFolderName.value.trim()
      if (!name) { return }

      try {
        const response = await fetch(`${apiBase}/mail/folders/create`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ user_id: session.userId, name }),
        })
        const data = await response.json()
        if (!response.ok) { throw new Error(data.error || 'Ошибка создания папки') }

        showNewFolderInput.value = false
        newFolderName.value = ''
        await loadFolders()
        showToast('Папка создана', 'success')
      } catch (error) {
        showToast('Ошибка: ' + error.message, 'error')
      }
    }

    function cancelNewFolder() {
      showNewFolderInput.value = false
      newFolderName.value = ''
    }

    function startRename(folder) {
      renamingFolder.value = { folder_id: folder.folder_id, newName: folder.name }
    }

    async function confirmRename() {
      if (!renamingFolder.value) { return }
      const newName = renamingFolder.value.newName.trim()
      if (!newName) { return }

      try {
        const response = await fetch(`${apiBase}/mail/folders/rename`, {
          method: 'PUT',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({
            folder_id: renamingFolder.value.folder_id,
            new_name: newName,
          }),
        })
        const data = await response.json()
        if (!response.ok) { throw new Error(data.error || 'Ошибка переименования') }

        renamingFolder.value = null
        await loadFolders()
        showToast('Папка переименована', 'success')
      } catch (error) {
        showToast('Ошибка: ' + error.message, 'error')
      }
    }

    async function deleteFolder(folderId) {
      try {
        const response = await fetch(
          `${apiBase}/mail/folders/delete?folder_id=${folderId}`,
          { method: 'DELETE' })
        const data = await response.json()
        if (!response.ok) { throw new Error(data.error || 'Ошибка удаления папки') }

        if (activeFolderId.value === folderId) {
          activeFolderId.value = 0
        }
        await loadFolders()
        showToast('Папка удалена', 'success')
      } catch (error) {
        showToast('Ошибка: ' + error.message, 'error')
      }
    }

    // ── Утилиты ──────────────────────────────────────────────────────────

    function truncate(text, length) {
      if (!text) { return '' }
      return text.length > length ? text.slice(0, length) + '…' : text
    }

    function formatDate(unixSeconds) {
      if (!unixSeconds) { return '' }
      return new Date(unixSeconds * 1000).toLocaleString('ru-RU', {
        day: '2-digit', month: 'long', year: 'numeric',
        hour: '2-digit', minute: '2-digit',
      })
    }

    function formatDateShort(unixSeconds) {
      if (!unixSeconds) { return '' }
      const date = new Date(unixSeconds * 1000)
      const now  = new Date()
      if (date.toDateString() === now.toDateString()) {
        return date.toLocaleTimeString('ru-RU', { hour: '2-digit', minute: '2-digit' })
      }
      return date.toLocaleDateString('ru-RU', { day: '2-digit', month: 'short' })
    }

    function mailWord(count) {
      const mod10  = count % 10
      const mod100 = count % 100
      if (mod10 === 1 && mod100 !== 11) { return 'письмо' }
      if (mod10 >= 2 && mod10 <= 4 && !(mod100 >= 12 && mod100 <= 14)) { return 'письма' }
      return 'писем'
    }

    // ── Инициализация ────────────────────────────────────────────────────

    onMounted(async () => {
      await loadFolders()
    })

    return {
      folders, mails, activeFolderId, activeFolderName,
      isLoading, isSending, view, openedMail, toasts,
      showNewFolderInput, newFolderName, newFolderInputRef,
      renamingFolder, compose, signatureLine,
      selectFolder, openMail, closeReader,
      deleteMail, moveMailToFolder,
      openCompose, closeCompose, sendMail,
      createFolder, cancelNewFolder,
      startRename, confirmRename, deleteFolder,
      truncate, formatDate, formatDateShort, mailWord,
    }
  }
}
</script>

<style scoped>
/* ── Layout ──────────────────────────────────────────────────────────────── */
.mail-layout {
  display: flex;
  height: 100vh;
  background: var(--bg);
  overflow: hidden;
}

/* ── Sidebar ─────────────────────────────────────────────────────────────── */
.mail-sidebar {
  width: 220px;
  min-width: 180px;
  background: var(--sidebar-bg);
  display: flex;
  flex-direction: column;
  padding: 16px 10px 16px;
  gap: 4px;
  overflow-y: auto;
}

.compose-btn {
  display: flex;
  align-items: center;
  gap: 8px;
  background: var(--accent);
  color: var(--accent-fg);
  border: none;
  border-radius: var(--radius-sm);
  padding: 10px 14px;
  font-size: 13px;
  font-weight: 600;
  cursor: pointer;
  transition: background var(--transition);
  margin-bottom: 10px;
  white-space: nowrap;
}
.compose-btn:hover { background: var(--accent-hover); }

.folder-nav {
  display: flex;
  flex-direction: column;
  gap: 2px;
  flex: 1;
}

.folder-item {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 8px 10px;
  border-radius: var(--radius-sm);
  color: rgba(220, 232, 245, 0.7);
  cursor: pointer;
  font-size: 13px;
  transition: background var(--transition), color var(--transition);
  position: relative;
}
.folder-item:hover { background: rgba(255,255,255,0.06); color: #dce8f5; }
.folder-item.active { background: var(--sidebar-act); color: #fff; }

.folder-icon { display: flex; align-items: center; flex-shrink: 0; }
.folder-name { flex: 1; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }

.folder-actions {
  display: none;
  gap: 2px;
  align-items: center;
}
.folder-item:hover .folder-actions { display: flex; }

.new-folder-btn {
  display: flex;
  align-items: center;
  gap: 6px;
  background: none;
  border: 1px dashed rgba(255,255,255,0.15);
  border-radius: var(--radius-sm);
  color: rgba(220, 232, 245, 0.45);
  padding: 7px 10px;
  font-size: 12px;
  cursor: pointer;
  transition: all var(--transition);
  margin-top: 8px;
}
.new-folder-btn:hover { border-color: rgba(255,255,255,0.3); color: rgba(220,232,245,0.8); }

.new-folder-form {
  display: flex;
  flex-direction: column;
  gap: 6px;
  padding: 8px 4px 0;
}

.folder-input {
  background: rgba(255,255,255,0.08);
  border: 1px solid rgba(255,255,255,0.15);
  border-radius: 6px;
  color: #dce8f5;
  padding: 6px 8px;
  font-size: 12px;
  outline: none;
  transition: border-color var(--transition);
}
.folder-input:focus { border-color: var(--accent); }
.folder-input::placeholder { color: rgba(220,232,245,0.35); }

.folder-input-actions { display: flex; gap: 5px; }

/* ── Main area ───────────────────────────────────────────────────────────── */
.mail-main {
  flex: 1;
  overflow: hidden;
  display: flex;
  flex-direction: column;
}

/* ── Panel header (shared) ───────────────────────────────────────────────── */
.panel-header {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 18px 24px 14px;
  border-bottom: 1px solid var(--border);
  background: var(--surface);
}
.panel-header h2 {
  font-size: 16px;
  font-weight: 600;
  color: var(--text);
}

/* ── Mail list ───────────────────────────────────────────────────────────── */
.mail-list-panel {
  display: flex;
  flex-direction: column;
  height: 100%;
}

.list-header {
  display: flex;
  align-items: baseline;
  gap: 10px;
  padding: 18px 24px 14px;
  border-bottom: 1px solid var(--border);
  background: var(--surface);
}
.list-header h2 { font-size: 16px; font-weight: 600; color: var(--text); }
.mail-count { font-size: 12px; color: var(--text-muted); }

.mail-list {
  overflow-y: auto;
  flex: 1;
}

.mail-row {
  display: flex;
  align-items: center;
  gap: 12px;
  padding: 13px 24px;
  border-bottom: 1px solid var(--border);
  cursor: pointer;
  transition: background var(--transition);
  background: var(--surface);
}
.mail-row:hover { background: var(--surface-alt); }
.mail-row.unread { background: color-mix(in srgb, var(--accent-glow) 30%, var(--surface)); }
.mail-row.unread:hover { background: color-mix(in srgb, var(--accent-glow) 50%, var(--surface-alt)); }

.mail-row-left {
  display: flex;
  align-items: center;
  gap: 8px;
  width: 170px;
  flex-shrink: 0;
}

.unread-dot {
  width: 7px;
  height: 7px;
  border-radius: 50%;
  background: var(--accent);
  flex-shrink: 0;
}

.mail-sender {
  font-size: 13px;
  font-weight: 600;
  color: var(--text);
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.mail-row-center {
  flex: 1;
  display: flex;
  gap: 10px;
  align-items: baseline;
  overflow: hidden;
}

.mail-subject {
  font-size: 13px;
  font-weight: 500;
  color: var(--text);
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
  max-width: 220px;
  flex-shrink: 0;
}

.mail-preview {
  font-size: 12px;
  color: var(--text-muted);
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}

.mail-row-right {
  display: flex;
  align-items: center;
  gap: 8px;
  flex-shrink: 0;
}

.mail-date { font-size: 11px; color: var(--text-muted); }

.delete-btn { opacity: 0; transition: opacity var(--transition); }
.mail-row:hover .delete-btn { opacity: 1; }

.state-placeholder {
  flex: 1;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 12px;
  color: var(--text-muted);
  font-size: 14px;
}

/* ── Mail reader ─────────────────────────────────────────────────────────── */
.mail-reader {
  display: flex;
  flex-direction: column;
  height: 100%;
  background: var(--surface);
}

.back-btn {
  display: flex;
  align-items: center;
  gap: 6px;
  background: none;
  border: none;
  color: var(--text-muted);
  font-size: 13px;
  cursor: pointer;
  padding: 0;
  transition: color var(--transition);
}
.back-btn:hover { color: var(--accent); }

.reader-actions {
  display: flex;
  align-items: center;
  gap: 10px;
}

.move-select {
  background: var(--surface-alt);
  border: 1px solid var(--border);
  border-radius: 6px;
  color: var(--text);
  padding: 5px 8px;
  font-size: 12px;
  cursor: pointer;
  outline: none;
}
.move-select:focus { border-color: var(--accent); }

.reader-content {
  padding: 28px 32px;
  overflow-y: auto;
  flex: 1;
}

.reader-subject {
  font-size: 20px;
  font-weight: 600;
  color: var(--text);
  margin-bottom: 12px;
}

.reader-meta {
  display: flex;
  align-items: center;
  gap: 8px;
  font-size: 13px;
  color: var(--text-muted);
  margin-bottom: 20px;
  flex-wrap: wrap;
}
.meta-sep { opacity: 0.4; }

.reader-attachment {
  display: flex;
  align-items: center;
  gap: 6px;
  padding: 8px 12px;
  background: var(--surface-alt);
  border: 1px solid var(--border);
  border-radius: 6px;
  font-size: 12px;
  color: var(--text-muted);
  margin-bottom: 20px;
  width: fit-content;
}

.reader-body {
  font-size: 14px;
  color: var(--text);
  line-height: 1.7;
  white-space: pre-wrap;
}

/* ── Compose ─────────────────────────────────────────────────────────────── */
.compose-panel {
  display: flex;
  flex-direction: column;
  height: 100%;
  background: var(--surface);
}

.compose-form {
  display: flex;
  flex-direction: column;
  flex: 1;
  padding: 20px 28px;
  gap: 14px;
  overflow-y: auto;
}

.form-field {
  display: flex;
  flex-direction: column;
  gap: 5px;
}
.form-field.grow { flex: 1; }

.field-label {
  font-size: 11px;
  font-weight: 600;
  text-transform: uppercase;
  letter-spacing: 0.05em;
  color: var(--text-muted);
}

.field-input {
  background: var(--surface-alt);
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  color: var(--text);
  padding: 9px 12px;
  font-size: 13px;
  outline: none;
  transition: border-color var(--transition);
  font-family: inherit;
}
.field-input:focus { border-color: var(--accent); }

.field-textarea {
  background: var(--surface-alt);
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  color: var(--text);
  padding: 10px 12px;
  font-size: 13px;
  font-family: inherit;
  line-height: 1.6;
  resize: none;
  outline: none;
  flex: 1;
  min-height: 160px;
  transition: border-color var(--transition);
}
.field-textarea:focus { border-color: var(--accent); }

.compose-signature {
  display: flex;
  flex-direction: column;
  gap: 3px;
  padding: 12px 14px;
  background: var(--surface-alt);
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
}
.signature-label { font-size: 12px; color: var(--text-muted); font-style: italic; }
.signature-value { font-size: 13px; color: var(--text); font-weight: 500; }

.compose-actions {
  display: flex;
  gap: 10px;
  padding-bottom: 4px;
}

/* ── Buttons ─────────────────────────────────────────────────────────────── */
.btn {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  padding: 9px 18px;
  border-radius: var(--radius-sm);
  border: 1px solid var(--border);
  background: var(--surface-alt);
  color: var(--text);
  font-size: 13px;
  font-weight: 500;
  cursor: pointer;
  transition: all var(--transition);
}
.btn:hover { border-color: var(--accent); color: var(--accent); }

.btn-primary {
  background: var(--accent);
  border-color: var(--accent);
  color: var(--accent-fg);
}
.btn-primary:hover { background: var(--accent-hover); border-color: var(--accent-hover); color: var(--accent-fg); }
.btn-primary:disabled { opacity: 0.6; cursor: not-allowed; }

.btn-sm {
  padding: 5px 10px;
  font-size: 11px;
  border-radius: 5px;
  border: 1px solid var(--border);
  background: var(--surface-alt);
  color: var(--text);
  cursor: pointer;
  transition: all var(--transition);
}
.btn-sm.btn-primary {
  background: var(--accent);
  border-color: var(--accent);
  color: var(--accent-fg);
}
.btn-sm:hover { border-color: var(--accent); }

.icon-btn {
  display: flex;
  align-items: center;
  justify-content: center;
  background: none;
  border: none;
  color: var(--text-muted);
  cursor: pointer;
  padding: 4px;
  border-radius: 4px;
  transition: all var(--transition);
}
.icon-btn:hover { background: var(--surface-alt); color: var(--text); }
.icon-btn.danger:hover { background: rgba(220,38,38,0.1); color: var(--danger); }

/* ── Toast ───────────────────────────────────────────────────────────────── */
.toast-container {
  position: fixed;
  bottom: 24px;
  right: 24px;
  display: flex;
  flex-direction: column;
  gap: 8px;
  z-index: 1000;
  pointer-events: none;
}

.toast {
  padding: 10px 16px;
  border-radius: var(--radius-sm);
  font-size: 13px;
  font-weight: 500;
  background: var(--surface);
  border: 1px solid var(--border);
  color: var(--text);
  box-shadow: var(--shadow);
  animation: slideIn 0.2s ease;
}
.toast.success { border-color: #16a34a; color: #16a34a; }
.toast.error   { border-color: var(--danger); color: var(--danger); }

@keyframes slideIn {
  from { opacity: 0; transform: translateX(20px); }
  to   { opacity: 1; transform: translateX(0); }
}
</style>