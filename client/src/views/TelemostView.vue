<template>
  <div class="app-layout">
    <AppSidebar />

    <div class="telemost-content">
      <!-- Левая панель: контакты и группы -->
      <div class="tm-panel" :class="{ 'mobile-hidden': isMobile && !showPanel }">
        <div class="tm-panel-header">
          <h2>Телемост</h2>
        </div>

        <div class="tm-search">
          <svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
               stroke-width="2" stroke-linecap="round">
            <circle cx="11" cy="11" r="8"/><line x1="21" y1="21" x2="16.65" y2="16.65"/>
          </svg>
          <input v-model="searchQuery" type="text" placeholder="Поиск..." />
        </div>

        <!-- Контакты -->
        <div class="tm-section">
          <div class="tm-section-title">Контакты</div>
          <div
            v-for="contact in filteredContacts"
            :key="contact.id"
            class="tm-item"
            :class="{ active: selected?.id === contact.id && selected?.type === 'contact' }"
            @click="select(contact, 'contact')"
          >
            <div class="tm-avatar" :style="{ background: contact.color }">
              {{ contact.initials }}
            </div>
            <div class="tm-item-info">
              <div class="tm-item-name">{{ contact.name }}</div>
              <div class="tm-item-sub">
                <span class="tm-status-dot" :class="contact.status"></span>
                {{ statusLabel(contact.status) }}
              </div>
            </div>
          </div>
          <div v-if="filteredContacts.length === 0" class="tm-empty-small">
            Ничего не найдено
          </div>
        </div>

        <!-- Группы -->
        <div class="tm-section">
          <div class="tm-section-title">
            Группы
            <button class="tm-add-btn" @click="openCreateGroup" title="Создать группу">
              <svg width="14" height="14" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2.5" stroke-linecap="round">
                <line x1="12" y1="5" x2="12" y2="19"/>
                <line x1="5" y1="12" x2="19" y2="12"/>
              </svg>
            </button>
          </div>
          <div
            v-for="group in filteredGroups"
            :key="group.id"
            class="tm-item"
            :class="{ active: selected?.id === group.id && selected?.type === 'group' }"
            @click="select(group, 'group')"
          >
            <div class="tm-avatar tm-avatar-group">
              <svg width="16" height="16" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2" stroke-linecap="round">
                <path d="M17 21v-2a4 4 0 0 0-4-4H5a4 4 0 0 0-4 4v2"/>
                <circle cx="9" cy="7" r="4"/>
                <path d="M23 21v-2a4 4 0 0 0-3-3.87"/>
                <path d="M16 3.13a4 4 0 0 1 0 7.75"/>
              </svg>
            </div>
            <div class="tm-item-info">
              <div class="tm-item-name">{{ group.name }}</div>
              <div class="tm-item-sub">{{ group.members.length }} участников</div>
            </div>
            <button class="tm-leave-btn" @click.stop="leaveGroup(group)" title="Выйти из группы">
              <svg width="13" height="13" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2" stroke-linecap="round">
                <path d="M9 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h4"/>
                <polyline points="16 17 21 12 16 7"/>
                <line x1="21" y1="12" x2="9" y2="12"/>
              </svg>
            </button>
          </div>
          <div v-if="filteredGroups.length === 0" class="tm-empty-small">
            {{ searchQuery ? 'Ничего не найдено' : 'Нет групп' }}
          </div>
        </div>
      </div>

      <!-- Основная область: монитор подключения -->
      <div class="tm-main" :class="{ 'mobile-hidden': isMobile && showPanel }">
        <div class="tm-main-header">
          <button v-if="isMobile" class="tm-back-btn" @click="showPanel = true">
            <svg width="18" height="18" viewBox="0 0 24 24" fill="none"
                 stroke="currentColor" stroke-width="2.5" stroke-linecap="round">
              <polyline points="15 18 9 12 15 6"/>
            </svg>
          </button>
          <span class="tm-main-title">
            {{ selected ? selected.name : 'Монитор подключения' }}
          </span>
          <div class="tm-conn-badge" :class="connectionState">
            <span class="tm-conn-dot"></span>
            {{ connLabel }}
          </div>
        </div>

        <!-- Пустое состояние / монитор -->
        <div class="tm-monitor">
          <div v-if="!selected" class="tm-no-call">
            <div class="tm-monitor-icon">
              <svg width="48" height="48" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="1.5" stroke-linecap="round">
                <path d="M23 7l-7 5 7 5V7z"/>
                <rect x="1" y="5" width="15" height="14" rx="2"/>
              </svg>
            </div>
            <p class="tm-no-call-title">Нет активных подключений</p>
            <p class="tm-no-call-hint">Выберите контакт или группу слева для начала сеанса</p>
          </div>

          <div v-else class="tm-call-stub">
            <!-- Видеоэкраны (заглушка) -->
            <div class="tm-video-grid">
              <div class="tm-video-remote">
                <div class="tm-video-placeholder">
                  <svg width="40" height="40" viewBox="0 0 24 24" fill="none"
                       stroke="currentColor" stroke-width="1.5" stroke-linecap="round">
                    <path d="M20 21v-2a4 4 0 0 0-4-4H8a4 4 0 0 0-4 4v2"/>
                    <circle cx="12" cy="7" r="4"/>
                  </svg>
                  <span>{{ selected.name }}</span>
                </div>
                <div class="tm-video-label">{{ selected.name }}</div>
              </div>
              <div class="tm-video-local">
                <div class="tm-video-placeholder small">
                  <svg width="24" height="24" viewBox="0 0 24 24" fill="none"
                       stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M20 21v-2a4 4 0 0 0-4-4H8a4 4 0 0 0-4 4v2"/>
                    <circle cx="12" cy="7" r="4"/>
                  </svg>
                </div>
                <div class="tm-video-label">Вы</div>
              </div>
            </div>

            <!-- Статистика подключения -->
            <div class="tm-stats">
              <div class="tm-stat">
                <div class="tm-stat-label">Задержка</div>
                <div class="tm-stat-value">— мс</div>
              </div>
              <div class="tm-stat">
                <div class="tm-stat-label">Качество</div>
                <div class="tm-stat-value">—</div>
              </div>
              <div class="tm-stat">
                <div class="tm-stat-label">Кодек</div>
                <div class="tm-stat-value">—</div>
              </div>
              <div class="tm-stat">
                <div class="tm-stat-label">Разрешение</div>
                <div class="tm-stat-value">—</div>
              </div>
            </div>

            <!-- Управление звонком -->
            <div class="tm-controls">
              <button class="tm-ctrl-btn" title="Микрофон">
                <svg width="20" height="20" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="2" stroke-linecap="round">
                  <path d="M12 1a3 3 0 0 0-3 3v8a3 3 0 0 0 6 0V4a3 3 0 0 0-3-3z"/>
                  <path d="M19 10v2a7 7 0 0 1-14 0v-2"/>
                  <line x1="12" y1="19" x2="12" y2="23"/>
                  <line x1="8" y1="23" x2="16" y2="23"/>
                </svg>
              </button>
              <button class="tm-ctrl-btn" title="Камера">
                <svg width="20" height="20" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="2" stroke-linecap="round">
                  <path d="M23 7l-7 5 7 5V7z"/>
                  <rect x="1" y="5" width="15" height="14" rx="2"/>
                </svg>
              </button>
              <button class="tm-ctrl-btn danger" @click="selected = null" title="Завершить">
                <svg width="20" height="20" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="2" stroke-linecap="round">
                  <path d="M10.68 13.31a16 16 0 0 0 3.41 2.6l1.27-1.27a2 2 0 0 1 2.11-.45 12.84 12.84 0 0 0 2.81.7 2 2 0 0 1 1.72 2v3a2 2 0 0 1-2.18 2 19.79 19.79 0 0 1-8.63-3.07C9.44 17.25 7.76 15.59 6.06 13.37a19.79 19.79 0 0 1-3.07-8.67A2 2 0 0 1 4.96 2.7h3a2 2 0 0 1 2 1.72 12.84 12.84 0 0 0 .7 2.81 2 2 0 0 1-.45 2.11L8.09 10.5"/>
                  <line x1="23" y1="1" x2="1" y2="23"/>
                </svg>
              </button>
              <button class="tm-ctrl-btn" title="Демонстрация экрана">
                <svg width="20" height="20" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="2" stroke-linecap="round">
                  <rect x="2" y="3" width="20" height="14" rx="2"/>
                  <line x1="8" y1="21" x2="16" y2="21"/>
                  <line x1="12" y1="17" x2="12" y2="21"/>
                </svg>
              </button>
            </div>
          </div>
        </div>
      </div>
    </div>

    <!-- Модал создания группы -->
    <div v-if="showCreateModal" class="tm-modal-backdrop" @click.self="showCreateModal = false">
      <div class="tm-modal">
        <div class="tm-modal-header">
          <h3>Создать группу</h3>
          <button class="tm-modal-close" @click="showCreateModal = false">
            <svg width="18" height="18" viewBox="0 0 24 24" fill="none"
                 stroke="currentColor" stroke-width="2.5" stroke-linecap="round">
              <line x1="18" y1="6" x2="6" y2="18"/>
              <line x1="6" y1="6" x2="18" y2="18"/>
            </svg>
          </button>
        </div>
        <div class="tm-modal-field">
          <label>Название группы</label>
          <input v-model="newGroupName" type="text" placeholder="Например: Команда разработки"
                 @keydown.enter="createGroup" />
        </div>
        <div class="tm-modal-field">
          <label>Участники</label>
          <div class="tm-member-list">
            <label v-for="c in contacts" :key="c.id" class="tm-member-row">
              <input type="checkbox" :value="c.id" v-model="newGroupMembers" />
              <div class="tm-avatar sm" :style="{ background: c.color }">{{ c.initials }}</div>
              {{ c.name }}
            </label>
          </div>
        </div>
        <div class="tm-modal-actions">
          <button class="tm-btn-outline" @click="showCreateModal = false">Отмена</button>
          <button class="tm-btn-accent" @click="createGroup">Создать</button>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, computed } from 'vue'
import AppSidebar from '../components/AppSidebar.vue'

const isMobile  = ref(window.innerWidth <= 768)
const showPanel = ref(true)

window.addEventListener('resize', () => {
  isMobile.value = window.innerWidth <= 768
})

// ── Заглушка данных ───────────────────────────────────────────────────────────
const contacts = ref([
  { id: 1, name: 'Алексей Петров',   initials: 'АП', color: '#0369a1', status: 'online'  },
  { id: 2, name: 'Мария Смирнова',   initials: 'МС', color: '#059669', status: 'online'  },
  { id: 3, name: 'Дмитрий Козлов',   initials: 'ДК', color: '#7c3aed', status: 'away'    },
  { id: 4, name: 'Елена Новикова',   initials: 'ЕН', color: '#b45309', status: 'offline' },
  { id: 5, name: 'Сергей Волков',    initials: 'СВ', color: '#dc2626', status: 'online'  },
  { id: 6, name: 'Анна Морозова',    initials: 'АМ', color: '#0284c7', status: 'away'    },
])

const groups = ref([
  { id: 101, name: 'Отдел разработки', members: [1, 2, 3, 5] },
  { id: 102, name: 'Руководство',      members: [1, 4, 6]    },
])

const searchQuery     = ref('')
const selected        = ref(null)
const connectionState = ref('idle')   // idle | connecting | connected

const connLabel = computed(() => ({
  idle:       'Не подключено',
  connecting: 'Подключение…',
  connected:  'Подключено',
}[connectionState.value]))

function statusLabel(s) {
  return { online: 'В сети', away: 'Отошёл', offline: 'Не в сети' }[s] || s
}

const filteredContacts = computed(() =>
  contacts.value.filter(c =>
    c.name.toLowerCase().includes(searchQuery.value.toLowerCase())
  )
)

const filteredGroups = computed(() =>
  groups.value.filter(g =>
    g.name.toLowerCase().includes(searchQuery.value.toLowerCase())
  )
)

function select(item, type) {
  selected.value = { ...item, type }
  if (isMobile.value) showPanel.value = false
}

// ── Создание группы ───────────────────────────────────────────────────────────
const showCreateModal = ref(false)
const newGroupName    = ref('')
const newGroupMembers = ref([])

function openCreateGroup() {
  newGroupName.value    = ''
  newGroupMembers.value = []
  showCreateModal.value = true
}

function createGroup() {
  const name = newGroupName.value.trim()
  if (!name) return
  const id = Date.now()
  groups.value.push({ id, name, members: [...newGroupMembers.value] })
  showCreateModal.value = false
}

// ── Выход из группы ───────────────────────────────────────────────────────────
function leaveGroup(group) {
  if (!confirm(`Выйти из группы «${group.name}»?`)) return
  groups.value = groups.value.filter(g => g.id !== group.id)
  if (selected.value?.id === group.id) selected.value = null
}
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
  padding: 12px 0 4px;
  overflow-y: auto;
  flex-shrink: 0;
}

.tm-section:last-child { flex: 1; }

.tm-section-title {
  font-size: 0.72rem;
  font-weight: 700;
  color: var(--text-muted);
  text-transform: uppercase;
  letter-spacing: 0.06em;
  padding: 0 16px 6px;
  display: flex;
  align-items: center;
  justify-content: space-between;
}

.tm-add-btn {
  width: 22px;
  height: 22px;
  border: none;
  border-radius: 5px;
  background: var(--surface-alt);
  color: var(--text-muted);
  display: flex;
  align-items: center;
  justify-content: center;
  cursor: pointer;
  transition: background var(--transition), color var(--transition);
}

.tm-add-btn:hover { background: var(--accent); color: white; }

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
  width: 36px;
  height: 36px;
  border-radius: 50%;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 0.8rem;
  font-weight: 700;
  color: white;
  flex-shrink: 0;
}

.tm-avatar.sm {
  width: 26px;
  height: 26px;
  font-size: 0.68rem;
  flex-shrink: 0;
}

.tm-avatar-group {
  background: var(--surface-alt);
  color: var(--text-muted);
  border: 1.5px solid var(--border);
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
  display: flex;
  align-items: center;
  gap: 5px;
  margin-top: 1px;
}

.tm-status-dot {
  width: 7px;
  height: 7px;
  border-radius: 50%;
  flex-shrink: 0;
}
.tm-status-dot.online  { background: #22c55e; }
.tm-status-dot.away    { background: #f59e0b; }
.tm-status-dot.offline { background: #64748b; }

.tm-leave-btn {
  width: 26px;
  height: 26px;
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

.tm-item:hover .tm-leave-btn { opacity: 1; }
.tm-leave-btn:hover { background: rgba(220, 38, 38, 0.12); color: var(--danger); }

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
.tm-conn-badge.connecting { background: rgba(245, 158, 11, 0.15); color: #f59e0b; }
.tm-conn-badge.connected  { background: rgba(34, 197, 94, 0.15);  color: #22c55e; }

.tm-conn-dot {
  width: 7px;
  height: 7px;
  border-radius: 50%;
  background: currentColor;
}

/* ── Монитор ── */
.tm-monitor {
  flex: 1;
  display: flex;
  align-items: center;
  justify-content: center;
  background: var(--bg);
  overflow: hidden;
}

/* Пустое состояние */
.tm-no-call {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 14px;
  text-align: center;
  padding: 40px;
}

.tm-monitor-icon {
  width: 80px;
  height: 80px;
  border-radius: 50%;
  background: var(--surface);
  border: 1.5px solid var(--border);
  display: flex;
  align-items: center;
  justify-content: center;
  color: var(--text-muted);
  margin-bottom: 4px;
}

.tm-no-call-title {
  font-size: 1.05rem;
  font-weight: 600;
  color: var(--text);
}

.tm-no-call-hint {
  font-size: 0.875rem;
  color: var(--text-muted);
  max-width: 300px;
  line-height: 1.6;
}

/* Заглушка звонка */
.tm-call-stub {
  width: 100%;
  height: 100%;
  display: flex;
  flex-direction: column;
  padding: 20px;
  gap: 16px;
}

.tm-video-grid {
  flex: 1;
  position: relative;
  background: #0b1120;
  border-radius: var(--radius);
  overflow: hidden;
  min-height: 0;
}

.tm-video-remote {
  width: 100%;
  height: 100%;
  display: flex;
  align-items: center;
  justify-content: center;
}

.tm-video-placeholder {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 12px;
  color: #4a5568;
}

.tm-video-placeholder span {
  font-size: 0.95rem;
  color: #64748b;
}

.tm-video-local {
  position: absolute;
  bottom: 12px;
  right: 12px;
  width: 120px;
  height: 80px;
  background: #152030;
  border-radius: 8px;
  border: 1.5px solid rgba(255,255,255,0.1);
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 4px;
}

.tm-video-placeholder.small { gap: 4px; color: #2d3748; }

.tm-video-label {
  position: absolute;
  bottom: 6px;
  left: 10px;
  font-size: 0.72rem;
  color: rgba(255,255,255,0.6);
}

.tm-video-local .tm-video-label {
  bottom: 4px;
  left: 6px;
  font-size: 0.65rem;
}

/* Статистика */
.tm-stats {
  display: flex;
  gap: 12px;
  flex-shrink: 0;
}

.tm-stat {
  flex: 1;
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: 8px;
  padding: 10px 14px;
  text-align: center;
}

.tm-stat-label {
  font-size: 0.72rem;
  color: var(--text-muted);
  text-transform: uppercase;
  letter-spacing: 0.04em;
  margin-bottom: 4px;
}

.tm-stat-value {
  font-size: 0.9rem;
  font-weight: 600;
  color: var(--text-muted);
}

/* Управление */
.tm-controls {
  display: flex;
  justify-content: center;
  gap: 12px;
  flex-shrink: 0;
}

.tm-ctrl-btn {
  width: 52px;
  height: 52px;
  border-radius: 50%;
  border: none;
  background: var(--surface);
  border: 1.5px solid var(--border);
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

.tm-ctrl-btn.danger {
  background: rgba(220, 38, 38, 0.12);
  border-color: rgba(220, 38, 38, 0.4);
  color: var(--danger);
}

.tm-ctrl-btn.danger:hover {
  background: var(--danger);
  color: white;
  border-color: var(--danger);
}

/* ── Модал ── */
.tm-modal-backdrop {
  position: fixed;
  inset: 0;
  background: rgba(0,0,0,0.55);
  display: flex;
  align-items: center;
  justify-content: center;
  z-index: 500;
  backdrop-filter: blur(2px);
}

.tm-modal {
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: var(--radius);
  padding: 28px;
  width: 420px;
  max-width: calc(100vw - 32px);
  max-height: 90dvh;
  overflow-y: auto;
}

.tm-modal-header {
  display: flex;
  align-items: center;
  justify-content: space-between;
  margin-bottom: 20px;
}

.tm-modal-header h3 { font-size: 1rem; }

.tm-modal-close {
  width: 30px;
  height: 30px;
  border: none;
  border-radius: 7px;
  background: transparent;
  color: var(--text-muted);
  display: flex;
  align-items: center;
  justify-content: center;
  cursor: pointer;
}

.tm-modal-close:hover { background: var(--surface-alt); color: var(--text); }

.tm-modal-field {
  display: flex;
  flex-direction: column;
  gap: 6px;
  margin-bottom: 16px;
}

.tm-modal-field label {
  font-size: 0.8rem;
  color: var(--text-muted);
}

.tm-modal-field input {
  padding: 9px 12px;
  background: var(--surface-alt);
  border: 1.5px solid var(--border);
  border-radius: var(--radius-sm);
  color: var(--text);
  font-size: 0.875rem;
  outline: none;
}

.tm-modal-field input:focus { border-color: var(--accent); }

.tm-member-list {
  display: flex;
  flex-direction: column;
  gap: 4px;
  max-height: 200px;
  overflow-y: auto;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  padding: 8px;
}

.tm-member-row {
  display: flex;
  align-items: center;
  gap: 10px;
  padding: 6px 8px;
  border-radius: 6px;
  cursor: pointer;
  font-size: 0.875rem;
  color: var(--text);
  transition: background var(--transition);
}

.tm-member-row:hover { background: var(--surface-alt); }

.tm-member-row input[type="checkbox"] {
  accent-color: var(--accent);
  width: 15px;
  height: 15px;
}

.tm-modal-actions {
  display: flex;
  justify-content: flex-end;
  gap: 10px;
  margin-top: 20px;
}

.tm-btn-outline {
  padding: 8px 18px;
  border-radius: var(--radius-sm);
  border: 1.5px solid var(--border);
  background: transparent;
  color: var(--text-muted);
  font-size: 0.875rem;
  cursor: pointer;
  transition: border-color var(--transition), color var(--transition);
}

.tm-btn-outline:hover { border-color: var(--accent); color: var(--accent); }

.tm-btn-accent {
  padding: 8px 18px;
  border-radius: var(--radius-sm);
  border: none;
  background: var(--accent);
  color: white;
  font-size: 0.875rem;
  font-weight: 600;
  cursor: pointer;
  transition: background var(--transition);
}

.tm-btn-accent:hover { background: var(--accent-hover); }

/* ══════════════════════════════════════════════════════════
   МОБАЙЛ
══════════════════════════════════════════════════════════ */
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
  .tm-stat  { padding: 8px 6px; }
  .tm-stat-label { font-size: 0.65rem; }
  .tm-stat-value { font-size: 0.8rem; }

  .tm-call-stub { padding: 12px; gap: 10px; }
  .tm-controls  { gap: 8px; }
  .tm-ctrl-btn  { width: 46px; height: 46px; }
}
</style>
