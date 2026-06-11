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
  window.innerWidth <= 768 ? true : localStorage.getItem('fileFolderPanelCollapsed') === 'true'
)
function toggleFolderPanel() {
  if (isMobile.value) {
    mobileFolderOpen.value = !mobileFolderOpen.value
  } else {
    folderPanelCollapsed.value = !folderPanelCollapsed.value
    localStorage.setItem('fileFolderPanelCollapsed', String(folderPanelCollapsed.value))
  }
}

// ── State ─────────────────────────────────────────────────────────────────────

const folders        = ref([])
const currentFolder  = ref(null)   // { folder_id, name, fs_path, is_shared, ... }
const subfolders     = ref([])
const files          = ref([])
const breadcrumb     = ref([])     // stack of folder objects
const loading        = ref(false)
const uploading      = ref(false)
const isDragOver     = ref(false)
const fileInputRef   = ref(null)
const toast          = ref({ show: false, message: '', type: 'success' })

// ── Toast ─────────────────────────────────────────────────────────────────────

let toastTimer = null
function showToast(msg, type = 'success') {
  if (toastTimer) clearTimeout(toastTimer)
  toast.value = { show: true, message: msg, type }
  toastTimer = setTimeout(() => { toast.value.show = false }, 3500)
}

// ── Load accessible folders ───────────────────────────────────────────────────

async function loadFolders() {
  try {
    const res = await apiFetch(`${getApiBase()}/files/folders?user_id=${session.userId}`)
    if (!res.ok) return
    const data = await res.json()
    folders.value = data.folders || []
  } catch {
    showToast(t('common.error'), 'error')
  }
}

// ── Navigate into folder ──────────────────────────────────────────────────────

async function openFolder(folder) {
  loading.value = true
  try {
    const res = await apiFetch(
      `${getApiBase()}/files/contents?folder_id=${folder.folder_id}&user_id=${session.userId}`
    )
    if (!res.ok) { showToast(t('common.error'), 'error'); return }
    const data = await res.json()

    currentFolder.value = folder
    subfolders.value = data.subfolders || []
    files.value      = data.files || []

    // Update breadcrumb
    const existing = breadcrumb.value.findIndex(b => b.folder_id === folder.folder_id)
    if (existing >= 0) {
      breadcrumb.value = breadcrumb.value.slice(0, existing + 1)
    } else {
      breadcrumb.value.push(folder)
    }
  } catch {
    showToast(t('common.error'), 'error')
  } finally {
    loading.value = false
  }
}

async function goHome() {
  currentFolder.value = null
  subfolders.value    = []
  files.value         = []
  breadcrumb.value    = []
}

async function navigateBreadcrumb(folder) {
  await openFolder(folder)
}

// ── Upload ────────────────────────────────────────────────────────────────────

function triggerFileInput() {
  fileInputRef.value?.click()
}

async function handleFileSelect(event) {
  const selected = Array.from(event.target.files || [])
  event.target.value = ''
  for (const file of selected) {
    await uploadFile(file)
  }
}

function onDrop(event) {
  isDragOver.value = false
  const dropped = Array.from(event.dataTransfer.files || [])
  dropped.forEach(uploadFile)
}

async function uploadFile(file) {
  if (!currentFolder.value) {
    showToast(t('files.chooseFolder'), 'error')
    return
  }
  uploading.value = true
  try {
    const form = new FormData()
    form.append('folder_id', currentFolder.value.folder_id)
    form.append('user_id', session.userId)
    // original_name перед file — Crow надёжнее парсит текстовые
    // части ДО бинарных в multipart-форме.
    form.append('original_name', file.name || '')
    form.append('file', file, file.name || '')

    const res = await apiFetch(`${getApiBase()}/files/upload`, {
      method: 'POST',
      body: form,
    })
    if (!res.ok) {
      const data = await res.json().catch(() => ({}))
      showToast(data.error || t('files.uploadError'), 'error')
      return
    }
    showToast(t('files.uploadSuccess', { name: file.name }), 'success')
    await openFolder(currentFolder.value)
  } catch {
    showToast(t('files.uploadError'), 'error')
  } finally {
    uploading.value = false
  }
}

// ── Download ──────────────────────────────────────────────────────────────────

async function downloadFile(file) {
  try {
    const res = await apiFetch(
      `${getApiBase()}/files/download?file_id=${file.file_id}&user_id=${session.userId}`
    )
    if (!res.ok) { showToast(t('files.downloadError'), 'error'); return }
    const blob = await res.blob()
    const url  = URL.createObjectURL(blob)
    const a    = document.createElement('a')
    a.href     = url
    a.download = file.name
    a.click()
    URL.revokeObjectURL(url)
  } catch {
    showToast(t('files.downloadError'), 'error')
  }
}

// ── Delete file ───────────────────────────────────────────────────────────────

async function deleteFile(file) {
  if (!confirm(t('files.deleteConfirm'))) return
  try {
    const res = await apiFetch(
      `${getApiBase()}/files/delete?file_id=${file.file_id}&user_id=${session.userId}`,
      { method: 'DELETE' }
    )
    if (!res.ok) { showToast(t('common.error'), 'error'); return }
    showToast(t('common.success'), 'success')
    await openFolder(currentFolder.value)
  } catch {
    showToast(t('common.error'), 'error')
  }
}

// ── Helpers ───────────────────────────────────────────────────────────────────

function formatSize(bytes) {
  const units = locale.value === 'en'
    ? ['B', 'KB', 'MB']
    : ['Б', 'КБ', 'МБ']
  if (!bytes) return '0 ' + units[0]
  if (bytes < 1024) return bytes + ' ' + units[0]
  if (bytes < 1048576) return (bytes / 1024).toFixed(1) + ' ' + units[1]
  return (bytes / 1048576).toFixed(1) + ' ' + units[2]
}

function formatDate(unixSec) {
  if (!unixSec) return ''
  const tag = locale.value === 'en' ? 'en-US' : 'ru-RU'
  return new Date(unixSec * 1000).toLocaleDateString(tag, {
    day: '2-digit', month: '2-digit', year: 'numeric',
    hour: '2-digit', minute: '2-digit',
  })
}

// Folders tree filtered for sidebar: only top-level (no parent)
const rootFolders = computed(() => folders.value.filter(f => !f.parent_id || f.parent_id === 0))

onMounted(() => {
  loadFolders()
})
</script>

<template>
  <div class="page-layout">
    <AppSidebar />

    <div class="fm-layout">

      <!-- ── Sidebar: папки ─────────────────────────────────────────── -->
      <div v-if="isMobile && mobileFolderOpen" class="mobile-backdrop" @click="mobileFolderOpen = false"></div>
      <aside class="folders-panel" :class="{ collapsed: !isMobile && folderPanelCollapsed, 'mobile-open': isMobile && mobileFolderOpen }">
        <div class="panel-header">
          <span v-if="!folderPanelCollapsed" class="panel-title">{{ t('files.folders') }}</span>
          <button class="panel-toggle" @click="toggleFolderPanel" :title="folderPanelCollapsed ? t('nav.expand') : t('nav.collapse')">
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
              <polyline v-if="folderPanelCollapsed" points="9,18 15,12 9,6"/>
              <polyline v-else points="15,18 9,12 15,6"/>
            </svg>
          </button>
        </div>

        <nav class="folder-list">
          <button
            class="folder-item"
            :class="{ active: !currentFolder }"
            :title="folderPanelCollapsed ? t('common.all') : ''"
            @click="goHome"
          >
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" style="flex-shrink:0">
              <path d="M3 9l9-7 9 7v11a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>
              <polyline points="9 22 9 12 15 12 15 22"/>
            </svg>
            <span v-if="!folderPanelCollapsed" class="folder-name">{{ t('common.all') }}</span>
          </button>

          <button
            v-for="folder in rootFolders"
            :key="folder.folder_id"
            class="folder-item"
            :class="{ active: currentFolder && currentFolder.folder_id === folder.folder_id }"
            :title="folderPanelCollapsed ? folder.name : ''"
            @click="openFolder(folder)"
          >
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" style="flex-shrink:0">
              <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/>
            </svg>
            <span v-if="!folderPanelCollapsed" class="folder-name">{{ folder.name }}</span>
          </button>
        </nav>
      </aside>

      <!-- ── Основная область ────────────────────────────────────────── -->
      <main class="fm-main">

        <!-- Breadcrumb -->
        <div class="breadcrumb-bar">
          <button v-if="isMobile" class="mobile-folder-toggle" @click="toggleFolderPanel" :title="t('files.folders')">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2">
              <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/>
            </svg>
          </button>
          <button class="bread-item" @click="goHome">{{ t('files.title') }}</button>
          <template v-for="(crumb, idx) in breadcrumb" :key="crumb.folder_id">
            <span class="bread-sep">/</span>
            <button
              class="bread-item"
              :class="{ active: idx === breadcrumb.length - 1 }"
              @click="navigateBreadcrumb(crumb)"
            >{{ crumb.name }}</button>
          </template>
        </div>

        <!-- Главная: список всех доступных папок -->
        <div v-if="!currentFolder" class="fm-home">
          <div class="section-header">
            <h2>{{ t('files.folders') }}</h2>
          </div>
          <div v-if="folders.length === 0" class="empty-state">
            {{ t('files.emptyFolder') }}
          </div>
          <div class="folders-grid">
            <div
              v-for="folder in folders"
              :key="folder.folder_id"
              class="folder-card"
              @click="openFolder(folder)"
            >
              <svg width="28" height="28" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.5">
                <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/>
              </svg>
              <div class="folder-card-name">{{ folder.name }}</div>
              <div class="folder-card-meta">{{ folder.is_shared ? t('files.shared') : t('files.private') }}</div>
            </div>
          </div>
        </div>

        <!-- Содержимое папки -->
        <div v-else class="fm-contents">
          <div class="section-header">
            <h2>{{ currentFolder.name }}</h2>

            <!-- Upload zone trigger -->
            <div
              class="upload-zone"
              :class="{ 'drag-over': isDragOver }"
              @click="triggerFileInput"
              @dragover.prevent="isDragOver = true"
              @dragleave.prevent="isDragOver = false"
              @drop.prevent="onDrop"
            >
              <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2">
                <polyline points="16 16 12 12 8 16"/>
                <line x1="12" y1="12" x2="12" y2="21"/>
                <path d="M20.39 18.39A5 5 0 0 0 18 9h-1.26A8 8 0 1 0 3 16.3"/>
              </svg>
              <span>{{ uploading ? t('files.uploading') : t('files.upload') }}</span>
            </div>
            <input
              ref="fileInputRef"
              type="file"
              multiple
              class="hidden-input"
              @change="handleFileSelect"
            />
          </div>

          <div v-if="loading" class="loading-note">{{ t('common.loading') }}</div>

          <!-- Subfolders -->
          <template v-if="subfolders.length > 0">
            <div class="subsection-title">{{ t('files.folders') }}</div>
            <div class="folders-grid">
              <div
                v-for="sf in subfolders"
                :key="sf.folder_id"
                class="folder-card"
                @click="openFolder(sf)"
              >
                <svg width="28" height="28" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.5">
                  <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/>
                </svg>
                <div class="folder-card-name">{{ sf.name }}</div>
              </div>
            </div>
          </template>

          <!-- Files -->
          <div class="subsection-title" style="margin-top:20px">{{ t('files.title') }}</div>

          <div v-if="files.length === 0 && !loading" class="empty-state">
            {{ t('files.emptyFolder') }}
          </div>

          <div class="files-list">
            <div
              v-for="file in files"
              :key="file.file_id"
              class="file-row"
            >
              <div class="file-row-name">
                <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2">
                  <path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z"/>
                  <polyline points="14 2 14 8 20 8"/>
                </svg>
                {{ file.name }}
              </div>
              <div class="file-row-size">{{ formatSize(file.size_bytes) }}</div>
              <div class="file-row-date">{{ formatDate(file.uploaded_at) }}</div>
              <div class="file-row-actions">
                <button class="icon-btn" :title="t('files.download')" @click="downloadFile(file)">
                  <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2">
                    <path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/>
                    <polyline points="7 10 12 15 17 10"/>
                    <line x1="12" y1="15" x2="12" y2="3"/>
                  </svg>
                </button>
                <button class="icon-btn danger" :title="t('files.delete')" @click="deleteFile(file)">
                  <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2">
                    <polyline points="3 6 5 6 21 6"/>
                    <path d="M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6"/>
                    <path d="M10 11v6M14 11v6"/>
                    <path d="M9 6V4a1 1 0 0 1 1-1h4a1 1 0 0 1 1 1v2"/>
                  </svg>
                </button>
              </div>
            </div>
          </div>
        </div>

      </main>
    </div>

    <!-- Toast -->
    <Transition name="toast-slide">
      <div v-if="toast.show" class="toast" :class="toast.type">
        {{ toast.message }}
      </div>
    </Transition>
  </div>
</template>

<style scoped>
.page-layout {
  display: flex;
  height: 100vh;
  height: 100dvh;
  overflow: hidden;
}

.fm-layout {
  flex: 1;
  display: flex;
  overflow: hidden;
}

/* ── Folder sidebar ── */
.folders-panel {
  width: 240px;
  min-width: 240px;
  flex-shrink: 0;
  background: var(--surface);
  border-right: 1px solid var(--border);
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
  justify-content: space-between;
  padding: 12px 10px 10px;
  border-bottom: 1px solid var(--border);
  flex-shrink: 0;
  min-height: 44px;
}

.panel-title {
  font-size: 0.75rem;
  font-weight: 600;
  color: var(--text-muted);
  text-transform: uppercase;
  letter-spacing: 0.06em;
  white-space: nowrap;
  overflow: hidden;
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
  color: var(--text-muted);
  cursor: pointer;
  transition: background 0.15s, color 0.15s;
}

.panel-toggle:hover {
  background: var(--surface-alt, #21253a);
  color: var(--text);
}

.folders-panel.collapsed .panel-header {
  justify-content: center;
}

.folder-list {
  flex: 1;
  overflow-y: auto;
  padding: 8px;
  display: flex;
  flex-direction: column;
  gap: 2px;
}

.folder-item {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 9px 10px;
  border: none;
  border-radius: 8px;
  background: transparent;
  color: var(--text-muted);
  font-size: 0.875rem;
  cursor: pointer;
  text-align: left;
  transition: background 0.15s, color 0.15s;
  width: 100%;
  overflow: hidden;
}

.folders-panel.collapsed .folder-item {
  justify-content: center;
  padding: 9px 0;
  gap: 0;
}

.folder-item:hover {
  background: var(--surface-alt, #21253a);
  color: var(--text);
}

.folder-item.active {
  background: var(--accent-glow, rgba(124,58,237,0.15));
  color: var(--accent);
}

.folder-name { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }

/* ── Main content ── */
.fm-main {
  flex: 1;
  display: flex;
  flex-direction: column;
  overflow: hidden;
  background: var(--bg, #0f1117);
}

.breadcrumb-bar {
  padding: 12px 24px;
  border-bottom: 1px solid var(--border);
  background: var(--surface);
  display: flex;
  align-items: center;
  gap: 4px;
  flex-shrink: 0;
  font-size: 0.85rem;
}

.bread-item {
  background: none;
  border: none;
  color: var(--text-muted);
  cursor: pointer;
  padding: 2px 6px;
  border-radius: 4px;
  font-size: 0.85rem;
  transition: color 0.15s, background 0.15s;
}
.bread-item:hover { background: var(--surface-alt, #21253a); color: var(--text); }
.bread-item.active { color: var(--text); cursor: default; }

.bread-sep { color: var(--text-muted); }

/* ── Home view ── */
.fm-home, .fm-contents {
  flex: 1;
  overflow-y: auto;
  padding: 20px 24px;
}

.section-header {
  display: flex;
  align-items: center;
  gap: 16px;
  margin-bottom: 20px;
}
.section-header h2 { font-size: 1rem; font-weight: 700; flex: 1; }

.subsection-title {
  font-size: 0.75rem;
  font-weight: 600;
  color: var(--text-muted);
  text-transform: uppercase;
  letter-spacing: 0.06em;
  margin-bottom: 10px;
}

.folders-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(160px, 1fr));
  gap: 12px;
  margin-bottom: 20px;
}

.folder-card {
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: 10px;
  padding: 16px;
  cursor: pointer;
  transition: border-color 0.15s, box-shadow 0.15s;
  display: flex;
  flex-direction: column;
  gap: 8px;
  color: var(--accent);
}
.folder-card:hover { border-color: var(--accent); box-shadow: 0 0 0 1px var(--accent-glow); }
.folder-card-name { font-size: 0.875rem; font-weight: 600; color: var(--text); }
.folder-card-meta { font-size: 0.75rem; color: var(--text-muted); }

/* ── Upload zone ── */
.upload-zone {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 8px 14px;
  border: 1.5px dashed var(--border);
  border-radius: 8px;
  cursor: pointer;
  font-size: 0.82rem;
  color: var(--text-muted);
  transition: border-color 0.15s, color 0.15s, background 0.15s;
}
.upload-zone:hover,
.upload-zone.drag-over { border-color: var(--accent); color: var(--accent); background: var(--accent-glow); }

.hidden-input { display: none; }

/* ── Files list ── */
.files-list { display: flex; flex-direction: column; gap: 4px; }

.file-row {
  display: grid;
  grid-template-columns: 1fr auto auto auto;
  gap: 16px;
  align-items: center;
  padding: 10px 16px;
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: 8px;
  font-size: 0.875rem;
  transition: border-color 0.15s;
}
.file-row:hover { border-color: var(--accent, #7c3aed); }

.file-row-name {
  display: flex;
  align-items: center;
  gap: 8px;
  color: var(--text);
  overflow: hidden;
  white-space: nowrap;
  text-overflow: ellipsis;
}
.file-row-name svg { flex-shrink: 0; color: var(--text-muted); }
.file-row-size { color: var(--text-muted); font-size: 0.78rem; white-space: nowrap; }
.file-row-date { color: var(--text-muted); font-size: 0.78rem; white-space: nowrap; }

.file-row-actions { display: flex; gap: 6px; }

.icon-btn {
  width: 28px; height: 28px;
  background: transparent;
  border: 1px solid var(--border);
  border-radius: 6px;
  color: var(--text-muted);
  cursor: pointer;
  display: flex; align-items: center; justify-content: center;
  transition: background 0.15s, border-color 0.15s, color 0.15s;
}
.icon-btn:hover { background: var(--surface-alt, #21253a); border-color: var(--accent); color: var(--accent); }
.icon-btn.danger:hover { border-color: var(--danger, #f38ba8); color: var(--danger, #f38ba8); background: rgba(243,139,168,0.08); }

/* ── Misc ── */
.empty-state {
  color: var(--text-muted);
  font-size: 0.9rem;
  padding: 40px 0;
  text-align: center;
}
.loading-note { color: var(--text-muted); font-size: 0.875rem; padding: 12px 0; }

/* ── Toast ── */
.toast {
  position: fixed;
  bottom: 24px;
  left: 50%;
  transform: translateX(-50%);
  background: var(--surface, #1a1d27);
  border: 1px solid var(--border);
  color: var(--text);
  padding: 10px 22px;
  border-radius: 20px;
  font-size: 0.875rem;
  z-index: 9999;
  box-shadow: 0 4px 20px rgba(0,0,0,0.35);
}
.toast.error { border-color: var(--danger, #f38ba8); }
.toast.success { border-color: var(--accent, #7c3aed); }

.toast-slide-enter-active,
.toast-slide-leave-active { transition: all 0.3s ease; }
.toast-slide-enter-from,
.toast-slide-leave-to { opacity: 0; transform: translateX(-50%) translateY(10px); }

/* ══════════════════════════════════════════════════════════
   МОБАЙЛ (≤ 768px)
══════════════════════════════════════════════════════════ */
@media (max-width: 768px) {
  .page-layout { position: relative; }

  /* Панель папок — полностью скрыта, выезжает как оверлей */
  .folders-panel {
    position: fixed;
    top: 0; left: 0; bottom: 0;
    z-index: 300;
    width: 260px;
    min-width: 260px;
    transform: translateX(-100%);
    transition: transform 0.25s ease;
    box-shadow: 4px 0 24px rgba(0,0,0,0.4);
  }

  .folders-panel.mobile-open {
    transform: translateX(0);
  }

  /* Шапка панели — отступ под бургер */
  .panel-header { padding-top: 64px; }

  /* Кнопку collapse в панели скрываем */
  .panel-toggle { display: none; }

  /* Бэкдроп */
  .mobile-backdrop {
    position: fixed;
    inset: 0;
    background: rgba(0,0,0,0.5);
    z-index: 299;
  }

  /* Кнопка открытия папок в breadcrumb */
  .mobile-folder-toggle {
    width: 32px;
    height: 32px;
    border: none;
    border-radius: 8px;
    background: var(--surface-alt);
    color: var(--text-muted);
    display: flex;
    align-items: center;
    justify-content: center;
    cursor: pointer;
    flex-shrink: 0;
    margin-right: 4px;
  }

  .fm-main { width: 100%; }

  /* Контент без отступа под панель (она скрыта) */
  .fm-home,
  .fm-contents { padding: 14px; }

  /* Grid папок — меньше колонки */
  .folders-grid { grid-template-columns: repeat(auto-fill, minmax(130px, 1fr)); }

  /* Строка файла: убираем дату, размер компактнее */
  .file-row {
    grid-template-columns: 1fr auto;
    grid-template-rows: auto auto;
    gap: 4px 10px;
    padding: 10px 12px;
  }
  .file-row-name   { grid-column: 1 / -1; }
  .file-row-size   { grid-column: 1; grid-row: 2; font-size: 0.72rem; }
  .file-row-date   { display: none; }
  .file-row-actions { grid-column: 2; grid-row: 2; }

  /* Upload zone полная ширина */
  .section-header { flex-wrap: wrap; }
  .upload-zone { width: 100%; }
}
</style>
