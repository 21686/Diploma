<template>
    <!-- Гамбургер-кнопка (только мобайл, когда сайдбар закрыт) -->
    <button v-if="isMobile && !mobileOpen" class="mobile-menu-btn" @click="openMobileSidebar" :aria-label="t('nav.openMenu')">
        <svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor"
             stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round">
            <line x1="3" y1="6" x2="21" y2="6"/>
            <line x1="3" y1="12" x2="21" y2="12"/>
            <line x1="3" y1="18" x2="21" y2="18"/>
        </svg>
    </button>

    <!-- Затемнение фона (мобайл) -->
    <div v-if="isMobile && mobileOpen" class="sidebar-backdrop" @click="closeMobileSidebar"></div>

    <div class="sidebar" :class="{ collapsed: isCollapsed, 'mobile-open': mobileOpen }" :style="sidebarDragStyle">
        <div class="sidebar-logo" title="Pulse">
            <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"
                stroke-linecap="round" stroke-linejoin="round">
                <polyline points="2,12 6,12 8,4 10,20 12,10 14,14 16,12 22,12" />
            </svg>
        </div>

        <!-- Bell notification button -->
        <div class="bell-wrap" :class="{ collapsed: isCollapsed }">
            <button
                class="bell-btn"
                :title="isCollapsed ? t('nav.notifications') : ''"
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
                <span v-if="!isCollapsed" class="nav-label">{{ t('nav.notifications') }}</span>
            </button>

            <!-- Мобайл: dropdown внутри сайдбара -->
            <div v-if="showBell && isMobile" class="bell-dropdown">
                <div class="bell-dropdown-header">
                    <span>{{ t('nav.upcomingDays') }}</span>
                    <span v-if="hasUnread" class="bell-unread-count">
                        {{ t('nav.unreadCount', { count: allNotifications.filter(n => !n.isRead).length }) }}
                    </span>
                </div>
                <div v-if="allNotifications.length === 0" class="bell-empty">
                    {{ t('nav.noUpcoming') }}
                </div>
                <div
                    v-for="notif in allNotifications"
                    :key="notif.id"
                    class="bell-event"
                    :class="{ unread: !notif.isRead }"
                    @click="markRead(notif)"
                >
                    <div class="bell-ev-icon" :class="notif.type">
                        <svg v-if="notif.type === 'event'" width="14" height="14" viewBox="0 0 24 24"
                             fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                            <rect x="3" y="4" width="18" height="18" rx="2"/>
                            <line x1="16" y1="2" x2="16" y2="6"/>
                            <line x1="8" y1="2" x2="8" y2="6"/>
                            <line x1="3" y1="10" x2="21" y2="10"/>
                        </svg>
                        <svg v-else width="14" height="14" viewBox="0 0 24 24"
                             fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round">
                            <polyline points="2,12 6,12 8,4 10,20 12,10 14,14 16,12 22,12"/>
                        </svg>
                    </div>
                    <div class="bell-ev-content">
                        <div class="bell-ev-title">{{ notif.title }}</div>
                        <div class="bell-ev-meta">
                            <span class="bell-ev-date">{{ formatDate(notif.date) }}</span>
                            <span v-if="notif.type === 'event' && notif.time" class="bell-ev-time">· {{ notif.time }}</span>
                            <span v-if="notif.type === 'card'" class="bell-ev-board">· {{ notif.boardName }}</span>
                        </div>
                    </div>
                    <span v-if="!notif.isRead" class="bell-new-dot"></span>
                </div>
            </div>
        </div>

        <!-- Десктоп: модальное окно уведомлений -->
        <Teleport to="body">
            <div v-if="showBell && !isMobile" class="notif-modal-backdrop" @click.self="showBell = false">
                <div class="notif-modal">
                    <div class="notif-modal-header">
                        <div class="notif-modal-title">
                            <svg width="18" height="18" viewBox="0 0 24 24" fill="none"
                                 stroke="currentColor" stroke-width="2" stroke-linecap="round">
                                <path d="M18 8A6 6 0 0 0 6 8c0 7-3 9-3 9h18s-3-2-3-9"/>
                                <path d="M13.73 21a2 2 0 0 1-3.46 0"/>
                            </svg>
                            {{ t('nav.notifications') }}
                            <span v-if="hasUnread" class="notif-modal-badge">
                                {{ t('nav.unreadCount', { count: allNotifications.filter(n => !n.isRead).length }) }}
                            </span>
                        </div>
                        <button class="notif-modal-close" @click="showBell = false">
                            <svg width="18" height="18" viewBox="0 0 24 24" fill="none"
                                 stroke="currentColor" stroke-width="2" stroke-linecap="round">
                                <line x1="18" y1="6" x2="6" y2="18"/>
                                <line x1="6" y1="6" x2="18" y2="18"/>
                            </svg>
                        </button>
                    </div>

                    <div v-if="allNotifications.length === 0" class="notif-modal-empty">
                        {{ t('nav.noUpcomingDays') }}
                    </div>

                    <div class="notif-modal-list">
                        <div
                            v-for="notif in allNotifications"
                            :key="notif.id"
                            class="notif-modal-item"
                            :class="{ unread: !notif.isRead }"
                            @click="markRead(notif)"
                        >
                            <div class="notif-modal-icon" :class="notif.type">
                                <svg v-if="notif.type === 'event'" width="16" height="16" viewBox="0 0 24 24"
                                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                                    <rect x="3" y="4" width="18" height="18" rx="2"/>
                                    <line x1="16" y1="2" x2="16" y2="6"/>
                                    <line x1="8" y1="2" x2="8" y2="6"/>
                                    <line x1="3" y1="10" x2="21" y2="10"/>
                                </svg>
                                <svg v-else width="16" height="16" viewBox="0 0 24 24"
                                     fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round">
                                    <polyline points="2,12 6,12 8,4 10,20 12,10 14,14 16,12 22,12"/>
                                </svg>
                            </div>

                            <div class="notif-modal-content">
                                <div class="notif-modal-item-title">{{ notif.title }}</div>
                                <div class="notif-modal-meta">
                                    <span class="notif-modal-date">{{ formatDate(notif.date) }}</span>
                                    <span v-if="notif.type === 'event' && notif.time" class="notif-modal-time">· {{ notif.time }}</span>
                                    <span v-if="notif.type === 'card'" class="notif-modal-board">· {{ notif.boardName }}</span>
                                </div>
                            </div>

                            <span v-if="!notif.isRead" class="notif-modal-unread-dot"></span>
                        </div>
                    </div>
                </div>
            </div>
        </Teleport>

        <nav class="sidebar-nav">
            <router-link
                v-for="item in navItems"
                :key="item.to"
                :to="item.to"
                class="sidebar-item"
                :class="{ active: $route.path === item.to }"
                :title="isCollapsed ? t(item.titleKey) : ''"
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
                <svg v-else-if="item.name === 'telemost'" width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M23 7l-7 5 7 5V7z"/>
                    <rect x="1" y="5" width="15" height="14" rx="2"/>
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
                <svg v-else-if="item.name === 'crm'" width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                    <path d="M16 21v-2a4 4 0 0 0-4-4H6a4 4 0 0 0-4 4v2"/>
                    <circle cx="9" cy="7" r="4"/>
                    <path d="M22 21v-2a4 4 0 0 0-3-3.87"/>
                    <path d="M16 3.13a4 4 0 0 1 0 7.75"/>
                </svg>
                <svg v-else width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/>
                </svg>
                <span v-if="!isCollapsed" class="nav-label">{{ t(item.titleKey) }}</span>
            </router-link>
        </nav>

        <div class="sidebar-bottom">
            <router-link
                to="/profile"
                class="sidebar-item profile-link"
                :class="{ active: $route.path === '/profile' }"
                :title="isCollapsed ? t('nav.profile') : ''"
            >
                <span class="profile-avatar">
                    <img v-if="avatarUrl" :src="avatarUrl" alt="" class="profile-avatar-img" />
                    <svg v-else width="20" height="20" viewBox="0 0 24 24" fill="none"
                         stroke="currentColor" stroke-width="2" stroke-linecap="round">
                        <path d="M20 21v-2a4 4 0 0 0-4-4H8a4 4 0 0 0-4 4v2"/>
                        <circle cx="12" cy="7" r="4"/>
                    </svg>
                </span>
                <span v-if="!isCollapsed" class="nav-label">{{ session.userName || t('nav.profile') }}</span>
            </router-link>

            <button v-if="!isMobile" class="toggle-btn" @click="toggleSidebar" :title="isCollapsed ? t('nav.expand') : t('nav.collapse')">
                <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                     stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                    <polyline v-if="isCollapsed" points="9,18 15,12 9,6"/>
                    <polyline v-else points="15,18 9,12 15,6"/>
                </svg>
            </button>
        </div>
    </div>
</template>

<script setup>
import { ref, computed, onMounted, onUnmounted, watch } from 'vue'
import { useRoute } from 'vue-router'
import { useI18n } from 'vue-i18n'
import { useSessionStore } from '../stores/session.js'
import { getApiBase, apiFetch } from '../api.js'

const API = getApiBase()
const { t, locale } = useI18n()
const session = useSessionStore()
const route   = useRoute()

const avatarUrl = computed(() => {
    if (!session.avatarPath || !session.userId) return ''
    return `${getApiBase()}/files/rawdownload?path=${encodeURIComponent(session.avatarPath)}&user_id=${session.userId}`
})

// ── Состояние сайдбара ────────────────────────────────────────────────────────
const collapsed  = ref(localStorage.getItem('sidebarCollapsed') === 'true')
const showBell   = ref(false)

// ── Мобайл ───────────────────────────────────────────────────────────────────
const isMobile  = ref(window.innerWidth <= 768)
const mobileOpen = ref(false)

// На мобайле collapsed не применяется — сайдбар всегда развёрнутый
const isCollapsed = computed(() => collapsed.value && !isMobile.value)

function openMobileSidebar()  { mobileOpen.value = true }
function closeMobileSidebar() { mobileOpen.value = false; dragOffset.value = null }

// Закрывать при смене страницы
watch(() => route.path, () => {
    if (isMobile.value) closeMobileSidebar()
})

// ── Свайп пальцем ─────────────────────────────────────────────────────────────
const SIDEBAR_W = 220       // ширина сайдбара на мобайле
const EDGE_ZONE = 50        // зона от левого края для открытия
const SNAP_THRESHOLD = 80   // минимальный свайп для открытия/закрытия

const dragOffset  = ref(null)   // null = без перетаскивания; число = текущий offset px
let _touchStartX  = 0
let _touchStartY  = 0
let _touchCurrX   = 0
let _isTracking   = false
let _trackingDir  = null        // 'h' | 'v' | null

// Вычисляемый inline-style для сайдбара
const sidebarDragStyle = computed(() => {
    if (!isMobile.value || dragOffset.value === null) return {}
    return {
        transform: `translateX(${dragOffset.value}px)`,
        transition: 'none',
    }
})

function onTouchStart(e) {
    if (!isMobile.value) return
    const x = e.touches[0].clientX
    const y = e.touches[0].clientY
    _touchStartX = x
    _touchStartY = y
    _touchCurrX  = x
    _trackingDir = null

    if (!mobileOpen.value && x < EDGE_ZONE) {
        _isTracking = true
    } else if (mobileOpen.value && x < SIDEBAR_W) {
        _isTracking = true
    } else {
        _isTracking = false
    }
}

function onTouchMove(e) {
    if (!isMobile.value || !_isTracking) return

    _touchCurrX   = e.touches[0].clientX
    const dx      = _touchCurrX - _touchStartX
    const dy      = Math.abs(e.touches[0].clientY - _touchStartY)

    // Определяем направление при первом движении
    if (_trackingDir === null && (Math.abs(dx) > 6 || dy > 6)) {
        _trackingDir = Math.abs(dx) >= dy ? 'h' : 'v'
    }

    if (_trackingDir === 'v') {
        _isTracking = false
        return
    }
    if (_trackingDir !== 'h') return

    // Предотвращаем вертикальный скролл при горизонтальном свайпе
    e.preventDefault()

    if (!mobileOpen.value) {
        // Открытие: сайдбар едет вправо от -SIDEBAR_W до 0
        dragOffset.value = Math.max(-SIDEBAR_W, Math.min(0, dx - SIDEBAR_W))
    } else {
        // Закрытие: сайдбар едет влево от 0 до -SIDEBAR_W
        dragOffset.value = Math.max(-SIDEBAR_W, Math.min(0, dx))
    }
}

function onTouchEnd() {
    if (!isMobile.value || !_isTracking) return
    _isTracking = false

    const dx = _touchCurrX - _touchStartX

    if (!mobileOpen.value) {
        mobileOpen.value = dx > SNAP_THRESHOLD
    } else {
        mobileOpen.value = dx > -SNAP_THRESHOLD
    }
    dragOffset.value = null
}

function onResize() {
    const wasDesktop = !isMobile.value
    isMobile.value   = window.innerWidth <= 768
    if (wasDesktop && isMobile.value) mobileOpen.value = false
}

// ── Данные уведомлений ────────────────────────────────────────────────────────
const upcomingEvents    = ref([])
const cardNotifications = ref([])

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

// ── Загрузка событий ──────────────────────────────────────────────────────────
async function loadCalendarEvents() {
    if (!session.userId) return
    try {
        const r = await apiFetch(`${API}/calendar/upcoming?user_id=${session.userId}&days=3`)
        const data = await r.json()
        upcomingEvents.value = data.events || []
    } catch (e) {
        console.error('Failed to load upcoming calendar events', e)
    }
}

async function loadUpcomingCards() {
    if (!session.userId) return
    try {
        const r = await apiFetch(`${API}/boards?user_id=${session.userId}`)
        const data = await r.json()
        const boards = data.boards || []
        const now   = Math.floor(Date.now() / 1000)
        const until = now + 3 * 86400
        const readIds = new Set(JSON.parse(localStorage.getItem('readCardIds') || '[]'))
        const cards = []
        for (const board of boards) {
            try {
                const br = await apiFetch(`${API}/boards/get?board_id=${board.board_id}&user_id=${session.userId}`)
                const bd = await br.json()
                for (const card of (bd.cards || [])) {
                    if (card.deadline && card.deadline >= now && card.deadline <= until) {
                        cards.push({ ...card, board_name: board.name, _read: readIds.has(card.card_id) })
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

async function markRead(notif) {
    if (notif.type === 'event') {
        if (notif.raw.is_read) return
        try {
            await apiFetch(`${API}/calendar/events/read`, {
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

function formatDate(ts) {
    const tag = locale.value === 'en' ? 'en-US' : 'ru-RU'
    return new Date(ts * 1000).toLocaleDateString(tag, { day: 'numeric', month: 'short' })
}

function onDocClick(e) {
    if (!isMobile.value) return
    if (!e.target.closest('.bell-wrap')) showBell.value = false
}

onMounted(() => {
    document.addEventListener('click', onDocClick)
    document.addEventListener('touchstart', onTouchStart, { passive: true })
    document.addEventListener('touchmove', onTouchMove, { passive: false })
    document.addEventListener('touchend', onTouchEnd, { passive: true })
    window.addEventListener('resize', onResize)

    loadUpcoming()
    const interval = setInterval(loadUpcoming, 60000)
    onUnmounted(() => {
        clearInterval(interval)
        document.removeEventListener('click', onDocClick)
        document.removeEventListener('touchstart', onTouchStart)
        document.removeEventListener('touchmove', onTouchMove)
        document.removeEventListener('touchend', onTouchEnd)
        window.removeEventListener('resize', onResize)
    })
})

const navItems = [
    { to: '/main',      name: 'main',      titleKey: 'nav.main'      },
    { to: '/mail',      name: 'mail',      titleKey: 'nav.mail'      },
    { to: '/messenger', name: 'messenger', titleKey: 'nav.messenger' },
    { to: '/telemost',  name: 'telemost',  titleKey: 'nav.telemost'  },
    { to: '/files',     name: 'files',     titleKey: 'nav.files'     },
    { to: '/boards',    name: 'boards',    titleKey: 'nav.boards'    },
    { to: '/crm',       name: 'crm',       titleKey: 'nav.crm'       },
    { to: '/calendar',  name: 'calendar',  titleKey: 'nav.calendar'  },
]
</script>

<style scoped>
/* ── Гамбургер (мобайл) ───────────────────────────────────────────────────── */
.mobile-menu-btn {
    position: fixed;
    top: 14px;
    left: 14px;
    z-index: 1100;
    width: 40px;
    height: 40px;
    border: none;
    border-radius: 10px;
    background: var(--sidebar-bg);
    color: #94a3b8;
    display: none;
    align-items: center;
    justify-content: center;
    cursor: pointer;
    box-shadow: 0 2px 8px rgba(0,0,0,0.25);
}

/* ── Затемнение ───────────────────────────────────────────────────────────── */
.sidebar-backdrop {
    display: none;
    position: fixed;
    inset: 0;
    background: rgba(0, 0, 0, 0.5);
    z-index: 999;
    backdrop-filter: blur(2px);
}

/* ── Сайдбар ─────────────────────────────────────────────────────────────── */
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
    transition: width 0.2s ease, min-width 0.2s ease, transform 0.3s ease;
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
    box-shadow: 0 4px 12px rgba(124, 58, 237, 0.4);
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
    z-index: 1200;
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
    background: rgba(124, 58, 237, 0.15);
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

.bell-ev-date  { color: var(--accent); font-weight: 600; }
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
    box-shadow: 0 4px 12px rgba(124, 58, 237, 0.3);
}

.nav-label {
    font-size: 0.875rem;
    font-weight: 500;
    overflow: hidden;
    text-overflow: ellipsis;
}

.profile-link .profile-avatar {
    width: 28px;
    height: 28px;
    border-radius: 50%;
    overflow: hidden;
    background: rgba(255, 255, 255, 0.08);
    display: flex;
    align-items: center;
    justify-content: center;
    flex-shrink: 0;
    margin-left: -4px;
}

.profile-link .profile-avatar svg {
    width: 18px;
    height: 18px;
}

.profile-avatar-img {
    width: 100%;
    height: 100%;
    object-fit: cover;
}

.sidebar.collapsed .profile-link .profile-avatar {
    margin-left: 0;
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

/* ══════════════════════════════════════════════════════════════════════════════
   МОБАЙЛ (≤ 768px)
══════════════════════════════════════════════════════════════════════════════ */
@media (max-width: 768px) {
    .mobile-menu-btn {
        display: flex;
    }

    .sidebar-backdrop {
        display: block;
    }

    .sidebar {
        position: fixed;
        top: 0;
        left: 0;
        height: 100dvh;
        z-index: 1000;
        /* Всегда развёрнутый на мобайле */
        width: 220px !important;
        min-width: 220px !important;
        /* Скрыт по умолчанию */
        transform: translateX(-100%);
        box-shadow: 4px 0 24px rgba(0, 0, 0, 0.4);
    }

    /* Открыт */
    .sidebar.mobile-open {
        transform: translateX(0);
    }

    /* Иконки всегда слева (не центрированы) на мобайле */
    .sidebar .sidebar-item {
        justify-content: flex-start;
        padding: 0 10px;
        gap: 12px;
    }

    /* Bell dropdown — bottom sheet */
    .bell-dropdown {
        position: fixed;
        left: 0;
        right: 0;
        bottom: 0;
        top: auto;
        width: 100%;
        max-height: 60dvh;
        border-radius: var(--radius) var(--radius) 0 0;
        border-bottom: none;
        z-index: 1300;
    }
}

/* ══════════════════════════════════════════════════════════════════════════════
   МОДАЛЬНОЕ ОКНО УВЕДОМЛЕНИЙ (десктоп)
══════════════════════════════════════════════════════════════════════════════ */
.notif-modal-backdrop {
    position: fixed;
    inset: 0;
    background: rgba(0, 0, 0, 0.45);
    backdrop-filter: blur(3px);
    z-index: 2000;
    display: flex;
    align-items: center;
    justify-content: center;
}

.notif-modal {
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: var(--radius);
    width: 480px;
    max-width: 90vw;
    max-height: 70vh;
    display: flex;
    flex-direction: column;
    box-shadow: 0 20px 60px rgba(0, 0, 0, 0.5);
    overflow: hidden;
}

.notif-modal-header {
    display: flex;
    align-items: center;
    justify-content: space-between;
    padding: 16px 18px;
    border-bottom: 1px solid var(--border);
    background: var(--surface-alt);
    flex-shrink: 0;
}

.notif-modal-title {
    display: flex;
    align-items: center;
    gap: 8px;
    font-size: 0.95rem;
    font-weight: 600;
    color: var(--text);
}

.notif-modal-badge {
    font-size: 0.72rem;
    font-weight: 600;
    color: #ef4444;
    background: rgba(239, 68, 68, 0.12);
    padding: 2px 7px;
    border-radius: 20px;
}

.notif-modal-close {
    display: flex;
    align-items: center;
    justify-content: center;
    width: 30px;
    height: 30px;
    border: none;
    border-radius: 6px;
    background: transparent;
    color: #94a3b8;
    cursor: pointer;
    transition: background 0.15s, color 0.15s;
}

.notif-modal-close:hover {
    background: rgba(255, 255, 255, 0.08);
    color: white;
}

.notif-modal-empty {
    padding: 40px 18px;
    text-align: center;
    font-size: 0.875rem;
    color: var(--text-muted);
}

.notif-modal-list {
    overflow-y: auto;
    flex: 1;
}

.notif-modal-item {
    display: flex;
    align-items: center;
    gap: 12px;
    padding: 12px 18px;
    border-bottom: 1px solid var(--border);
    cursor: pointer;
    transition: background 0.15s;
}

.notif-modal-item:last-child { border-bottom: none; }
.notif-modal-item:hover { background: var(--surface-alt); }
.notif-modal-item.unread { background: var(--accent-glow); }

.notif-modal-icon {
    width: 34px;
    height: 34px;
    border-radius: 8px;
    display: flex;
    align-items: center;
    justify-content: center;
    flex-shrink: 0;
}

.notif-modal-icon.event {
    background: rgba(124, 58, 237, 0.15);
    color: var(--accent);
}

.notif-modal-icon.card {
    background: rgba(16, 185, 129, 0.15);
    color: #10b981;
}

.notif-modal-content { flex: 1; min-width: 0; }

.notif-modal-item-title {
    font-size: 0.9rem;
    font-weight: 500;
    color: var(--text);
    white-space: nowrap;
    overflow: hidden;
    text-overflow: ellipsis;
}

.notif-modal-meta {
    display: flex;
    gap: 4px;
    font-size: 0.78rem;
    color: var(--text-muted);
    margin-top: 3px;
}

.notif-modal-date  { color: var(--accent); font-weight: 600; }
.notif-modal-board { color: #10b981; }

.notif-modal-unread-dot {
    width: 8px;
    height: 8px;
    background: #ef4444;
    border-radius: 50%;
    flex-shrink: 0;
}
</style>
