<template>
    <div class="sidebar" :class="{ collapsed }">
        <div class="sidebar-logo" title="Pulse">
            <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"
                stroke-linecap="round" stroke-linejoin="round">
                <polyline points="2,12 6,12 8,4 10,20 12,10 14,14 16,12 22,12" />
            </svg>
        </div>

        <!-- Bell notification button -->
        <div class="bell-wrap" :class="{ collapsed }">
            <button
                class="bell-btn"
                :title="collapsed ? 'Уведомления' : ''"
                @click="toggleBell"
            >
                <span class="bell-icon-wrap">
                    <svg width="20" height="20" viewBox="0 0 24 24" fill="none"
                         stroke="currentColor" stroke-width="2" stroke-linecap="round">
                        <path d="M18 8A6 6 0 0 0 6 8c0 7-3 9-3 9h18s-3-2-3-9"/>
                        <path d="M13.73 21a2 2 0 0 1-3.46 0"/>
                    </svg>
                    <span v-if="hasUnread" class="bell-dot"></span>
                </span>
                <span v-if="!collapsed" class="nav-label">Уведомления</span>
            </button>

            <!-- Dropdown -->
            <div v-if="showBell" class="bell-dropdown">
                <div class="bell-dropdown-header">
                    <span>Ближайшие 3 дня</span>
                    <span v-if="hasUnread" class="bell-unread-count">
                        {{ allNotifications.filter(n => !n.isRead).length }} новых
                    </span>
                </div>

                <div v-if="allNotifications.length === 0" class="bell-empty">
                    Нет предстоящих уведомлений
                </div>

                <div
                    v-for="notif in allNotifications"
                    :key="notif.id"
                    class="bell-event"
                    :class="{ unread: !notif.isRead }"
                    @click="markRead(notif)"
                >
                    <!-- Иконка типа -->
                    <div class="bell-ev-icon" :class="notif.type">
                        <!-- Событие календаря -->
                        <svg v-if="notif.type === 'event'" width="14" height="14" viewBox="0 0 24 24"
                             fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                            <rect x="3" y="4" width="18" height="18" rx="2"/>
                            <line x1="16" y1="2" x2="16" y2="6"/>
                            <line x1="8" y1="2" x2="8" y2="6"/>
                            <line x1="3" y1="10" x2="21" y2="10"/>
                        </svg>
                        <!-- Задача (пульс) -->
                        <svg v-else width="14" height="14" viewBox="0 0 24 24"
                             fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round">
                            <polyline points="2,12 6,12 8,4 10,20 12,10 14,14 16,12 22,12"/>
                        </svg>
                    </div>

                    <div class="bell-ev-content">
                        <div class="bell-ev-title">{{ notif.title }}</div>
                        <div class="bell-ev-meta">
                            <span class="bell-ev-date">{{ formatDate(notif.date) }}</span>
                            <span v-if="notif.type === 'event' && notif.time" class="bell-ev-time">
                                · {{ notif.time }}
                            </span>
                            <span v-if="notif.type === 'card'" class="bell-ev-board">
                                · {{ notif.boardName }}
                            </span>
                        </div>
                    </div>

                    <span v-if="!notif.isRead" class="bell-new-dot"></span>
                </div>
            </div>
        </div>

        <nav class="sidebar-nav">
            <router-link
                v-for="item in navItems"
                :key="item.to"
                :to="item.to"
                class="sidebar-item"
                :class="{ active: $route.path === item.to }"
                :title="collapsed ? item.title : ''"
            >
                <svg v-if="item.name === 'main'" width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                    <path d="M3 9l9-7 9 7v11a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>
                    <polyline points="9 22 9 12 15 12 15 22"/>
                </svg>
                <svg v-else-if="item.name === 'mail'" width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M4 4h16c1.1 0 2 .9 2 2v12c0 1.1-.9 2-2 2H4c-1.1 0-2-.9-2-2V6c0-1.1.9-2 2-2z"/>
                    <polyline points="22,6 12,13 2,6"/>
                </svg>
                <svg v-else-if="item.name === 'messenger'" width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z"/>
                </svg>
                <svg v-else-if="item.name === 'boards'" width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <rect x="3" y="3" width="7" height="9" rx="1"/>
                    <rect x="14" y="3" width="7" height="5" rx="1"/>
                    <rect x="14" y="12" width="7" height="9" rx="1"/>
                    <rect x="3" y="16" width="7" height="5" rx="1"/>
                </svg>
                <svg v-else-if="item.name === 'calendar'" width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <rect x="3" y="4" width="18" height="18" rx="2"/>
                    <line x1="16" y1="2" x2="16" y2="6"/>
                    <line x1="8" y1="2" x2="8" y2="6"/>
                    <line x1="3" y1="10" x2="21" y2="10"/>
                </svg>
                <svg v-else width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/>
                </svg>
                <span v-if="!collapsed" class="nav-label">{{ item.title }}</span>
            </router-link>
        </nav>

        <div class="sidebar-bottom">
            <router-link
                to="/profile"
                class="sidebar-item"
                :class="{ active: $route.path === '/profile' }"
                :title="collapsed ? 'Профиль' : ''"
            >
                <svg width="20" height="20" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M20 21v-2a4 4 0 0 0-4-4H8a4 4 0 0 0-4 4v2"/>
                    <circle cx="12" cy="7" r="4"/>
                </svg>
                <span v-if="!collapsed" class="nav-label">Профиль</span>
            </router-link>

            <button class="toggle-btn" @click="toggleSidebar" :title="collapsed ? 'Развернуть' : 'Свернуть'">
                <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                     stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                    <polyline v-if="collapsed" points="9,18 15,12 9,6"/>
                    <polyline v-else points="15,18 9,12 15,6"/>
                </svg>
            </button>
        </div>
    </div>
</template>

<script setup>
import { ref, computed, onMounted, onUnmounted } from 'vue'
import { useSessionStore } from '../stores/session.js'
import { API_BASE } from '../api.js'

const session = useSessionStore()
const API = API_BASE

const collapsed  = ref(localStorage.getItem('sidebarCollapsed') === 'true')
const showBell   = ref(false)

// ── Данные уведомлений ────────────────────────────────────────────────────────
const upcomingEvents   = ref([])   // события календаря (is_read — серверный)
const cardNotifications = ref([])  // задачи с дедлайнами (_read — localStorage)

// ── Объединённый список уведомлений ───────────────────────────────────────────
const allNotifications = computed(() => {
    const evItems = upcomingEvents.value.map(e => ({
        type: 'event',
        id: `e-${e.event_id}`,
        title: e.title,
        date: e.event_date,
        time: e.event_time,
        isRead: e.is_read,
        raw: e,
    }))

    const cardItems = cardNotifications.value.map(c => ({
        type: 'card',
        id: `c-${c.card_id}`,
        title: c.title,
        date: c.deadline,
        time: null,
        boardName: c.board_name,
        isRead: c._read,
        raw: c,
    }))

    return [...evItems, ...cardItems].sort((a, b) => a.date - b.date)
})

const hasUnread = computed(() => allNotifications.value.some(n => !n.isRead))

// ── Боковая панель ────────────────────────────────────────────────────────────
function toggleSidebar() {
    collapsed.value = !collapsed.value
    localStorage.setItem('sidebarCollapsed', String(collapsed.value))
}

function toggleBell() {
    showBell.value = !showBell.value
    if (showBell.value) loadUpcoming()
}

// ── Загрузка событий календаря ────────────────────────────────────────────────
async function loadCalendarEvents() {
    if (!session.userId) return
    try {
        const r = await fetch(`${API}/calendar/upcoming?user_id=${session.userId}&days=3`)
        const data = await r.json()
        upcomingEvents.value = data.events || []
    } catch (e) {
        console.error('Failed to load upcoming calendar events', e)
    }
}

// ── Загрузка задач с ближайшими дедлайнами ────────────────────────────────────
async function loadUpcomingCards() {
    if (!session.userId) return
    try {
        const r = await fetch(`${API}/boards?user_id=${session.userId}`)
        const data = await r.json()
        const boards = data.boards || []

        const now   = Math.floor(Date.now() / 1000)
        const until = now + 3 * 86400

        // Прочитанные card_id из localStorage
        const readIds = new Set(JSON.parse(localStorage.getItem('readCardIds') || '[]'))

        const cards = []
        for (const board of boards) {
            try {
                const br = await fetch(`${API}/boards/get?board_id=${board.board_id}&user_id=${session.userId}`)
                const bd = await br.json()
                for (const card of (bd.cards || [])) {
                    if (card.deadline && card.deadline >= now && card.deadline <= until) {
                        cards.push({
                            ...card,
                            board_name: board.name,
                            _read: readIds.has(card.card_id),
                        })
                    }
                }
            } catch { /* пропускаем недоступную доску */ }
        }
        cardNotifications.value = cards
    } catch (e) {
        console.error('Failed to load upcoming board cards', e)
    }
}

async function loadUpcoming() {
    await Promise.all([loadCalendarEvents(), loadUpcomingCards()])
}

// ── Пометить как прочитанное ──────────────────────────────────────────────────
async function markRead(notif) {
    if (notif.type === 'event') {
        if (notif.raw.is_read) return
        try {
            await fetch(`${API}/calendar/events/read`, {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ event_id: notif.raw.event_id, user_id: session.userId }),
            })
            notif.raw.is_read = true
        } catch (e) {
            console.error('Failed to mark event read', e)
        }
    } else {
        if (notif.raw._read) return
        notif.raw._read = true
        const ids = JSON.parse(localStorage.getItem('readCardIds') || '[]')
        if (!ids.includes(notif.raw.card_id)) {
            ids.push(notif.raw.card_id)
            localStorage.setItem('readCardIds', JSON.stringify(ids))
        }
    }
}

// ── Форматирование даты ───────────────────────────────────────────────────────
function formatDate(ts) {
    return new Date(ts * 1000).toLocaleDateString('ru-RU', { day: 'numeric', month: 'short' })
}

// ── Закрытие по клику снаружи ─────────────────────────────────────────────────
function onDocClick(e) {
    if (!e.target.closest('.bell-wrap')) showBell.value = false
}

onMounted(() => {
    document.addEventListener('click', onDocClick)
    loadUpcoming()
    const interval = setInterval(loadUpcoming, 60000)
    onUnmounted(() => {
        clearInterval(interval)
        document.removeEventListener('click', onDocClick)
    })
})

const navItems = [
    { to: '/main',      name: 'main',      title: 'Главная'    },
    { to: '/mail',      name: 'mail',      title: 'Почта'      },
    { to: '/messenger', name: 'messenger', title: 'Мессенджер' },
    { to: '/files',     name: 'files',     title: 'Файлы'      },
    { to: '/boards',    name: 'boards',    title: 'Доски задач' },
    { to: '/calendar',  name: 'calendar',  title: 'Календарь'  },
]
</script>

<style scoped>
.sidebar {
    width: 220px;
    min-width: 220px;
    background: var(--sidebar-bg);
    display: flex;
    flex-direction: column;
    align-items: stretch;
    padding: 16px 0;
    gap: 4px;
    flex-shrink: 0;
    transition: width 0.2s ease, min-width 0.2s ease;
    overflow: hidden;
}

.sidebar.collapsed {
    width: 72px;
    min-width: 72px;
}

.sidebar-logo {
    width: 44px;
    height: 44px;
    background: var(--accent);
    border-radius: 12px;
    display: flex;
    align-items: center;
    justify-content: center;
    margin: 0 auto 16px;
    box-shadow: 0 4px 12px rgba(2, 132, 199, 0.4);
    flex-shrink: 0;
}

.sidebar-logo svg {
    width: 24px;
    height: 24px;
    color: white;
}

/* ── Bell ─────────────────────────────────────────────────────────────────── */
.bell-wrap {
    position: relative;
    padding: 0 10px;
    margin-bottom: 4px;
}

.bell-wrap.collapsed {
    padding: 0;
    display: flex;
    justify-content: center;
}

.bell-btn {
    display: flex;
    align-items: center;
    gap: 12px;
    width: 100%;
    height: 44px;
    padding: 0 10px;
    border: none;
    border-radius: 10px;
    background: transparent;
    color: #94a3b8;
    cursor: pointer;
    transition: background var(--transition), color var(--transition);
    white-space: nowrap;
    overflow: hidden;
}

.collapsed .bell-btn {
    justify-content: center;
    padding: 0;
    width: 44px;
    gap: 0;
}

.bell-btn:hover {
    background: rgba(255, 255, 255, 0.08);
    color: white;
}

.bell-icon-wrap {
    position: relative;
    width: 20px;
    height: 20px;
    flex-shrink: 0;
    display: flex;
    align-items: center;
    justify-content: center;
}

.bell-dot {
    position: absolute;
    top: -2px;
    right: -2px;
    width: 8px;
    height: 8px;
    background: #ef4444;
    border-radius: 50%;
    border: 1.5px solid var(--sidebar-bg);
}

/* ── Dropdown ─────────────────────────────────────────────────────────────── */
.bell-dropdown {
    position: absolute;
    left: calc(100% + 4px);
    top: 0;
    width: 310px;
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: var(--radius);
    box-shadow: 0 8px 24px rgba(0, 0, 0, 0.3);
    z-index: 500;
    overflow: hidden;
    max-height: 480px;
    overflow-y: auto;
}

.bell-wrap.collapsed .bell-dropdown {
    left: calc(100% + 8px);
}

.bell-dropdown-header {
    padding: 10px 14px;
    font-size: 0.78rem;
    font-weight: 600;
    color: var(--text-muted);
    text-transform: uppercase;
    letter-spacing: 0.04em;
    border-bottom: 1px solid var(--border);
    background: var(--surface-alt);
    display: flex;
    align-items: center;
    justify-content: space-between;
}

.bell-unread-count {
    font-size: 0.72rem;
    font-weight: 600;
    color: #ef4444;
    text-transform: none;
    letter-spacing: 0;
}

.bell-empty {
    padding: 16px 14px;
    font-size: 0.875rem;
    color: var(--text-muted);
}

/* ── Notification item ────────────────────────────────────────────────────── */
.bell-event {
    padding: 10px 14px;
    border-bottom: 1px solid var(--border);
    cursor: pointer;
    transition: background var(--transition);
    display: flex;
    align-items: center;
    gap: 10px;
}

.bell-event:last-child { border-bottom: none; }
.bell-event:hover { background: var(--surface-alt); }
.bell-event.unread { background: var(--accent-glow); }

.bell-ev-icon {
    width: 28px;
    height: 28px;
    border-radius: 6px;
    display: flex;
    align-items: center;
    justify-content: center;
    flex-shrink: 0;
}

.bell-ev-icon.event {
    background: rgba(2, 132, 199, 0.15);
    color: var(--accent);
}

.bell-ev-icon.card {
    background: rgba(16, 185, 129, 0.15);
    color: #10b981;
}

.bell-ev-content {
    flex: 1;
    min-width: 0;
}

.bell-ev-title {
    font-size: 0.85rem;
    color: var(--text);
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
    font-weight: 500;
}

.bell-ev-meta {
    font-size: 0.75rem;
    color: var(--text-muted);
    margin-top: 2px;
    display: flex;
    gap: 2px;
}

.bell-ev-date { color: var(--accent); font-weight: 600; }
.bell-ev-board { color: #10b981; }

.bell-new-dot {
    width: 7px;
    height: 7px;
    background: #ef4444;
    border-radius: 50%;
    flex-shrink: 0;
}

/* ── Nav ──────────────────────────────────────────────────────────────────── */
.sidebar-nav {
    display: flex;
    flex-direction: column;
    gap: 2px;
    flex: 1;
    padding: 0 10px;
    overflow: hidden;
}

.sidebar-bottom {
    padding: 0 10px;
    border-top: 1px solid rgba(255, 255, 255, 0.07);
    padding-top: 8px;
    display: flex;
    flex-direction: column;
    gap: 4px;
}

.sidebar-item {
    display: flex;
    align-items: center;
    gap: 12px;
    height: 44px;
    padding: 0 10px;
    border-radius: 10px;
    text-decoration: none;
    color: #94a3b8;
    transition: background var(--transition), color var(--transition);
    white-space: nowrap;
    overflow: hidden;
    flex-shrink: 0;
}

.sidebar.collapsed .sidebar-item {
    justify-content: center;
    padding: 0;
    gap: 0;
}

.sidebar-item:hover {
    background: rgba(255, 255, 255, 0.08);
    color: white;
}

.sidebar-item.active {
    background: var(--sidebar-act);
    color: white;
    box-shadow: 0 4px 12px rgba(2, 132, 199, 0.3);
}

.nav-label {
    font-size: 0.875rem;
    font-weight: 500;
    overflow: hidden;
    text-overflow: ellipsis;
}

.toggle-btn {
    display: flex;
    align-items: center;
    justify-content: center;
    height: 36px;
    width: 100%;
    border: none;
    border-radius: 8px;
    background: transparent;
    color: #94a3b8;
    cursor: pointer;
    transition: background var(--transition), color var(--transition);
}

.toggle-btn:hover {
    background: rgba(255, 255, 255, 0.08);
    color: white;
}
</style>
