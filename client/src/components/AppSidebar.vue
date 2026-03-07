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
            <div v-if="showBell" class="bell-dropdown" :class="{ 'collapsed-dropdown': collapsed }">
                <div class="bell-dropdown-header">Ближайшие 3 дня</div>
                <div v-if="upcomingEvents.length === 0" class="bell-empty">
                    Нет предстоящих событий
                </div>
                <div
                    v-for="ev in upcomingEvents"
                    :key="ev.event_id"
                    class="bell-event"
                    :class="{ unread: !ev.is_read }"
                    @click="markRead(ev)"
                >
                    <div class="bell-ev-date">{{ formatEventDate(ev.event_date) }}</div>
                    <div class="bell-ev-title">{{ ev.title }}</div>
                    <div class="bell-ev-time">{{ ev.event_time }}</div>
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

const session = useSessionStore()
const API = 'http://localhost:50501/api/v1'

const collapsed = ref(localStorage.getItem('sidebarCollapsed') === 'true')
const showBell = ref(false)
const upcomingEvents = ref([])

function toggleSidebar() {
    collapsed.value = !collapsed.value
    localStorage.setItem('sidebarCollapsed', String(collapsed.value))
}

function toggleBell() {
    showBell.value = !showBell.value
    if (showBell.value) {
        loadUpcoming()
    }
}

const hasUnread = computed(() => upcomingEvents.value.some(e => !e.is_read))

async function loadUpcoming() {
    if (!session.userId) return
    try {
        const r = await fetch(`${API}/calendar/upcoming?user_id=${session.userId}&days=3`)
        const data = await r.json()
        upcomingEvents.value = data.events || []
    } catch (e) {
        console.error('Failed to load upcoming events', e)
    }
}

async function markRead(ev) {
    if (ev.is_read) return
    try {
        await fetch(`${API}/calendar/events/read`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ event_id: ev.event_id, user_id: session.userId })
        })
        ev.is_read = true
    } catch (e) {
        console.error('Failed to mark read', e)
    }
}

function formatEventDate(ts) {
    return new Date(ts * 1000).toLocaleDateString('ru-RU', {
        day: 'numeric', month: 'short'
    })
}

// Close bell dropdown when clicking outside
function onDocClick(e) {
    if (!e.target.closest('.bell-wrap')) {
        showBell.value = false
    }
}

onMounted(() => {
    document.addEventListener('click', onDocClick)
    loadUpcoming()
    // Refresh every 60 seconds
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

/* ── Bell */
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

.bell-dropdown {
    position: absolute;
    left: calc(100% + 4px);
    top: 0;
    width: 280px;
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: var(--radius);
    box-shadow: 0 8px 24px rgba(0,0,0,0.3);
    z-index: 500;
    overflow: hidden;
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
}

.bell-empty {
    padding: 16px 14px;
    font-size: 0.875rem;
    color: var(--text-muted);
}

.bell-event {
    padding: 10px 14px;
    border-bottom: 1px solid var(--border);
    cursor: pointer;
    transition: background var(--transition);
    display: flex;
    align-items: center;
    gap: 8px;
}

.bell-event:last-child {
    border-bottom: none;
}

.bell-event:hover {
    background: var(--surface-alt);
}

.bell-event.unread {
    background: var(--accent-glow);
}

.bell-ev-date {
    font-size: 0.75rem;
    color: var(--accent);
    min-width: 48px;
    font-weight: 600;
}

.bell-ev-title {
    flex: 1;
    font-size: 0.85rem;
    color: var(--text);
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
}

.bell-ev-time {
    font-size: 0.75rem;
    color: var(--text-muted);
    min-width: 36px;
    text-align: right;
}

/* ── Nav */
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
