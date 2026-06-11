<template>
    <div class="layout">
        <AppSidebar />

        <div class="calendar-root">
            <!-- ── Header ─────────────────────────────────────────── -->
            <div class="cal-header">
                <div class="cal-today-label">
                    {{ t('calendar.today') }}: <strong>{{ todayFormatted }}</strong>
                </div>
                <div class="cal-nav">
                    <button class="nav-btn" @click="prevMonth">
                        <svg width="16" height="16" viewBox="0 0 24 24" fill="none"
                             stroke="currentColor" stroke-width="2" stroke-linecap="round">
                            <polyline points="15 18 9 12 15 6"/>
                        </svg>
                    </button>
                    <span class="cal-month-title">{{ monthTitle }}</span>
                    <button class="nav-btn" @click="nextMonth">
                        <svg width="16" height="16" viewBox="0 0 24 24" fill="none"
                             stroke="currentColor" stroke-width="2" stroke-linecap="round">
                            <polyline points="9 18 15 12 9 6"/>
                        </svg>
                    </button>
                </div>

                <!-- Легенда -->
                <div class="cal-legend">
                    <span class="legend-dot personal"></span><span class="legend-label">{{ t('calendar.legendEvent') }}</span>
                    <span class="legend-dot dept"></span><span class="legend-label">{{ t('calendar.legendDept') }}</span>
                    <span class="legend-pulse">
                        <svg width="12" height="8" viewBox="0 0 24 16" fill="none" stroke="currentColor"
                             stroke-width="2.5" stroke-linecap="round">
                            <polyline points="0,8 4,8 6,0 8,16 10,6 12,10 14,8 18,8"/>
                        </svg>
                    </span><span class="legend-label">{{ t('calendar.legendDeadline') }}</span>
                </div>
            </div>

            <!-- ── Calendar grid ──────────────────────────────────── -->
            <div class="cal-grid-wrap">
                <div class="cal-weekdays">
                    <div v-for="d in weekdays" :key="d" class="cal-wday">{{ d }}</div>
                </div>
                <div class="cal-days">
                    <div
                        v-for="(cell, idx) in calendarCells"
                        :key="idx"
                        class="cal-cell"
                        :class="{
                            'other-month': !cell.currentMonth,
                            'today': cell.isToday,
                            'has-items': cell.events.length > 0 || cell.cards.length > 0,
                            'selected': cell.dateStr === selectedDateStr
                        }"
                        @click="selectDay(cell)"
                    >
                        <span class="cell-num">{{ cell.day }}</span>
                        <div class="cell-indicators">
                            <!-- Точки событий календаря -->
                            <span
                                v-for="ev in cell.events.slice(0, 2)"
                                :key="'e' + ev.event_id"
                                class="event-dot"
                                :class="ev.department_id > 0 ? 'dept' : 'personal'"
                            ></span>
                            <!-- Значок пульса для задач с дедлайнами -->
                            <span v-if="cell.cards.length > 0" class="pulse-indicator" :title="t('calendar.cardsCount', { count: cell.cards.length })">
                                <svg width="14" height="9" viewBox="0 0 24 16" fill="none"
                                     stroke="currentColor" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round">
                                    <polyline points="0,8 4,8 6,0 8,16 10,6 12,10 14,8 24,8"/>
                                </svg>
                                <span v-if="cell.cards.length > 1" class="pulse-count">{{ cell.cards.length }}</span>
                            </span>
                        </div>
                    </div>
                </div>
            </div>

            <!-- ── Selected day panel ─────────────────────────────── -->
            <div v-if="selectedDateStr" class="day-panel">
                <div class="day-panel-header">
                    <span>{{ selectedDayLabel }}</span>
                    <button class="btn-primary" @click="openCreateModal">{{ t('calendar.addEvent') }}</button>
                </div>

                <div v-if="selectedDayEvents.length === 0 && selectedDayCards.length === 0" class="no-events">
                    {{ t('calendar.noEvents') }}
                </div>

                <!-- Календарные события -->
                <div
                    v-for="ev in selectedDayEvents"
                    :key="'ev-' + ev.event_id"
                    class="event-item"
                    :class="ev.department_id > 0 ? 'ev-dept' : 'ev-personal'"
                >
                    <div class="ev-time">{{ ev.event_time }}</div>
                    <div class="ev-body">
                        <div class="ev-title">{{ ev.title }}</div>
                        <div v-if="ev.department_id > 0" class="ev-badge dept-badge">{{ t('calendar.deptBadge') }}</div>
                    </div>
                    <button
                        v-if="ev.user_id === session.userId"
                        class="ev-delete"
                        :title="t('common.delete')"
                        @click="deleteEvent(ev)"
                    >
                        <svg width="14" height="14" viewBox="0 0 24 24" fill="none"
                             stroke="currentColor" stroke-width="2">
                            <polyline points="3 6 5 6 21 6"/>
                            <path d="M19 6l-1 14H6L5 6"/>
                        </svg>
                    </button>
                </div>

                <!-- Задачи с дедлайнами (из досок) -->
                <div
                    v-for="card in selectedDayCards"
                    :key="'card-' + card.card_id"
                    class="event-item ev-card"
                >
                    <!-- Значок пульса -->
                    <div class="ev-pulse-icon">
                        <svg width="16" height="10" viewBox="0 0 24 16" fill="none"
                             stroke="currentColor" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round">
                            <polyline points="0,8 4,8 6,0 8,16 10,6 12,10 14,8 24,8"/>
                        </svg>
                    </div>
                    <div class="ev-body">
                        <div class="ev-title">{{ card.title }}</div>
                        <div class="ev-badge card-badge">
                            {{ card.board_name }} · {{ t('calendar.deadline') }}
                            <span class="priority-tag" :class="'prio-' + card.priority">
                                {{ priorityLabel(card.priority) }}
                            </span>
                        </div>
                    </div>
                </div>
            </div>
        </div>

        <!-- ── Create event modal ─────────────────────────────────── -->
        <div v-if="showCreate" class="modal-backdrop" @click.self="showCreate = false">
            <div class="modal">
                <div class="modal-header">
                    <h3>{{ t('calendar.addEventTitle') }}</h3>
                    <button class="btn-icon" @click="showCreate = false">
                        <svg width="18" height="18" viewBox="0 0 24 24" fill="none"
                             stroke="currentColor" stroke-width="2">
                            <line x1="18" y1="6" x2="6" y2="18"/>
                            <line x1="6" y1="6" x2="18" y2="18"/>
                        </svg>
                    </button>
                </div>
                <div class="modal-body">
                    <label class="field-label">{{ t('calendar.eventTitle') }}</label>
                    <input v-model="newEvent.title" class="field-input" :placeholder="t('calendar.eventTitle')"/>

                    <label class="field-label">{{ t('calendar.eventTime') }}</label>
                    <input v-model="newEvent.time" type="time" class="field-input"/>

                    <template v-if="isDeptHead">
                        <label class="field-label">{{ t('calendar.visibility') }}</label>
                        <select v-model="newEvent.departmentId" class="field-input">
                            <option :value="0">{{ t('calendar.personalOnly') }}</option>
                            <option :value="myDeptId">{{ t('calendar.forAllDept') }}</option>
                        </select>
                    </template>
                </div>
                <div class="modal-footer">
                    <button class="btn-outline" @click="showCreate = false">{{ t('common.cancel') }}</button>
                    <button class="btn-primary" @click="createEvent" :disabled="creating">
                        {{ creating ? t('calendar.creating') : t('common.create') }}
                    </button>
                </div>
            </div>
        </div>
    </div>
</template>

<script setup>
import { ref, computed, onMounted } from 'vue'
import { useI18n } from 'vue-i18n'
import AppSidebar from '../components/AppSidebar.vue'
import { useSessionStore } from '../stores/session.js'
import { getApiBase, apiFetch } from '../api.js'

const { t, tm, locale } = useI18n()
const session = useSessionStore()

// ── State ─────────────────────────────────────────────────────────────────────
const today = new Date()
today.setHours(0, 0, 0, 0)

const viewYear  = ref(today.getFullYear())
const viewMonth = ref(today.getMonth())  // 0-indexed

const events    = ref([])   // события календаря за текущий месяц
const boardCards = ref([])  // задачи с дедлайнами за текущий месяц

const selectedDateStr = ref(null)
const showCreate  = ref(false)
const creating    = ref(false)
const isDeptHead  = ref(false)
const myDeptId    = ref(0)

const newEvent = ref({ title: '', time: '09:00', departmentId: 0 })

// ── Константы ─────────────────────────────────────────────────────────────────
// tm() возвращает «сырое» сообщение (массив/объект). t() стрингифицирует
// массив — поэтому именно tm для weekdays. Зависимость от locale обеспечивает
// реактивность при переключении языка.
const weekdays = computed(() => {
    void locale.value
    return tm('calendar.weekdays')
})

function priorityLabel(p) {
    return {
        low:    t('boards.priorityLow'),
        medium: t('boards.priorityMedium'),
        high:   t('boards.priorityHigh'),
    }[p] || p
}

function localeTag() {
    return locale.value === 'en' ? 'en-US' : 'ru-RU'
}

// ── Computed ──────────────────────────────────────────────────────────────────
const todayFormatted = computed(() =>
    today.toLocaleDateString(localeTag(), { weekday: 'long', year: 'numeric', month: 'long', day: 'numeric' })
)

const monthTitle = computed(() => {
    const d = new Date(viewYear.value, viewMonth.value, 1)
    return d.toLocaleDateString(localeTag(), { month: 'long', year: 'numeric' })
})

const calendarCells = computed(() => {
    const year  = viewYear.value
    const month = viewMonth.value

    const firstDay  = new Date(year, month, 1)
    const totalDays = new Date(year, month + 1, 0).getDate()
    const startDow  = (firstDay.getDay() + 6) % 7  // Mon=0..Sun=6

    const cells = []

    for (let i = startDow - 1; i >= 0; i--) {
        cells.push(makeCell(new Date(year, month, -i), false))
    }
    for (let d = 1; d <= totalDays; d++) {
        cells.push(makeCell(new Date(year, month, d), true))
    }
    const remaining = 42 - cells.length
    for (let d = 1; d <= remaining; d++) {
        cells.push(makeCell(new Date(year, month + 1, d), false))
    }

    return cells
})

function makeCell(date, currentMonth) {
    const dateStr  = toDateStr(date)
    const isToday  = dateStr === toDateStr(today)

    const dayEvents = events.value.filter(e => {
        return toDateStr(new Date(e.event_date * 1000)) === dateStr
    })
    const dayCards = boardCards.value.filter(c => {
        if (!c.deadline) return false
        return toDateStr(new Date(c.deadline * 1000)) === dateStr
    })

    return { day: date.getDate(), dateStr, currentMonth, isToday, events: dayEvents, cards: dayCards }
}

function toDateStr(d) {
    return `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, '0')}-${String(d.getDate()).padStart(2, '0')}`
}

const selectedDayEvents = computed(() => {
    if (!selectedDateStr.value) return []
    return events.value
        .filter(e => toDateStr(new Date(e.event_date * 1000)) === selectedDateStr.value)
        .sort((a, b) => a.event_time.localeCompare(b.event_time))
})

const selectedDayCards = computed(() => {
    if (!selectedDateStr.value) return []
    return boardCards.value.filter(c => {
        if (!c.deadline) return false
        return toDateStr(new Date(c.deadline * 1000)) === selectedDateStr.value
    })
})

const selectedDayLabel = computed(() => {
    if (!selectedDateStr.value) return ''
    const [y, m, d] = selectedDateStr.value.split('-').map(Number)
    return new Date(y, m - 1, d).toLocaleDateString(localeTag(), {
        weekday: 'long', day: 'numeric', month: 'long',
    })
})

// ── Навигация ─────────────────────────────────────────────────────────────────
function prevMonth() {
    if (viewMonth.value === 0) { viewMonth.value = 11; viewYear.value-- }
    else { viewMonth.value-- }
    loadAll()
}

function nextMonth() {
    if (viewMonth.value === 11) { viewMonth.value = 0; viewYear.value++ }
    else { viewMonth.value++ }
    loadAll()
}

// ── Загрузка данных ───────────────────────────────────────────────────────────
function monthRange() {
    const y = viewYear.value
    const m = viewMonth.value
    return {
        dateFrom: Math.floor(new Date(y, m, 1).getTime() / 1000),
        dateTo:   Math.floor(new Date(y, m + 1, 0, 23, 59, 59).getTime() / 1000),
    }
}

async function loadEvents() {
    const { dateFrom, dateTo } = monthRange()
    try {
        const r = await apiFetch(`${getApiBase()}/calendar/events?user_id=${session.userId}&date_from=${dateFrom}&date_to=${dateTo}`)
        const data = await r.json()
        events.value = data.events || []
    } catch (e) {
        console.error('Failed to load calendar events', e)
    }
}

async function loadBoardCards() {
    if (!session.userId) return
    try {
        const r = await apiFetch(`${getApiBase()}/boards?user_id=${session.userId}`)
        const data = await r.json()
        const boards = data.boards || []

        const { dateFrom, dateTo } = monthRange()
        const cards = []

        for (const board of boards) {
            try {
                const br = await apiFetch(`${getApiBase()}/boards/get?board_id=${board.board_id}&user_id=${session.userId}`)
                const bd = await br.json()
                for (const card of (bd.cards || [])) {
                    if (card.deadline && card.deadline >= dateFrom && card.deadline <= dateTo) {
                        cards.push({ ...card, board_name: board.name })
                    }
                }
            } catch { /* пропускаем недоступную доску */ }
        }

        boardCards.value = cards
    } catch (e) {
        console.error('Failed to load board cards', e)
    }
}

async function loadAll() {
    await Promise.all([loadEvents(), loadBoardCards()])
}

async function loadDeptHeadStatus() {
    try {
        const r = await apiFetch(`${getApiBase()}/calendar/department-head?user_id=${session.userId}`)
        const data = await r.json()
        isDeptHead.value = data.is_head || false
        myDeptId.value   = data.department_id || 0
    } catch (e) {
        console.error('Failed to check dept head status', e)
    }
}

// ── Действия ──────────────────────────────────────────────────────────────────
function selectDay(cell) {
    selectedDateStr.value = cell.dateStr
}

function openCreateModal() {
    newEvent.value = { title: '', time: '09:00', departmentId: 0 }
    showCreate.value = true
}

async function createEvent() {
    if (!newEvent.value.title.trim()) return
    creating.value = true

    const [y, m, d] = selectedDateStr.value.split('-').map(Number)
    const eventDate = Math.floor(new Date(y, m - 1, d).getTime() / 1000)

    try {
        const r = await apiFetch(`${getApiBase()}/calendar/events/create`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                user_id:       session.userId,
                title:         newEvent.value.title.trim(),
                event_date:    eventDate,
                event_time:    newEvent.value.time,
                department_id: newEvent.value.departmentId,
            }),
        })
        const data = await r.json()
        if (data.event_id) events.value.push(data)
        showCreate.value = false
    } catch (e) {
        console.error('Failed to create event', e)
    } finally {
        creating.value = false
    }
}

async function deleteEvent(ev) {
    try {
        await apiFetch(`${getApiBase()}/calendar/events/delete?event_id=${ev.event_id}&user_id=${session.userId}`, {
            method: 'DELETE',
        })
        events.value = events.value.filter(e => e.event_id !== ev.event_id)
    } catch (e) {
        console.error('Failed to delete event', e)
    }
}

onMounted(async () => {
    selectedDateStr.value = toDateStr(today)
    await Promise.all([loadAll(), loadDeptHeadStatus()])
})
</script>

<style scoped>
.layout {
    display: flex;
    height: 100vh;
    height: 100dvh;
    background: var(--bg);
    overflow: hidden;
}

.calendar-root {
    flex: 1;
    display: flex;
    flex-direction: column;
    padding: 24px;
    gap: 20px;
    overflow-y: auto;
    min-width: 0;
}

/* ── Header ──────────────────────────────────────────────────────────────── */
.cal-header {
    display: flex;
    align-items: center;
    flex-wrap: wrap;
    gap: 12px;
}

.cal-today-label {
    font-size: 1rem;
    color: var(--text-muted);
    flex: 1;
}

.cal-today-label strong {
    color: var(--text);
    text-transform: capitalize;
}

.cal-nav {
    display: flex;
    align-items: center;
    gap: 16px;
}

.cal-month-title {
    font-size: 1.1rem;
    font-weight: 600;
    color: var(--text);
    min-width: 200px;
    text-align: center;
    text-transform: capitalize;
}

.nav-btn {
    width: 36px;
    height: 36px;
    border: 1px solid var(--border);
    border-radius: 8px;
    background: var(--surface);
    color: var(--text);
    cursor: pointer;
    display: flex;
    align-items: center;
    justify-content: center;
    transition: background var(--transition);
}

.nav-btn:hover { background: var(--surface-alt); }

/* Легенда */
.cal-legend {
    display: flex;
    align-items: center;
    gap: 6px;
    font-size: 0.78rem;
    color: var(--text-muted);
}

.legend-dot {
    width: 8px;
    height: 8px;
    border-radius: 50%;
}

.legend-dot.personal { background: var(--accent); }
.legend-dot.dept     { background: #f59e0b; }

.legend-pulse {
    display: flex;
    align-items: center;
    color: #10b981;
}

.legend-label { margin-right: 8px; }

/* ── Calendar grid ───────────────────────────────────────────────────────── */
.cal-grid-wrap {
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: var(--radius);
    overflow: hidden;
}

.cal-weekdays {
    display: grid;
    grid-template-columns: repeat(7, 1fr);
    background: var(--surface-alt);
    border-bottom: 1px solid var(--border);
}

.cal-wday {
    padding: 10px 0;
    text-align: center;
    font-size: 0.8rem;
    font-weight: 600;
    color: var(--text-muted);
    text-transform: uppercase;
}

.cal-days {
    display: grid;
    grid-template-columns: repeat(7, 1fr);
}

.cal-cell {
    min-height: 80px;
    padding: 8px;
    border-right: 1px solid var(--border);
    border-bottom: 1px solid var(--border);
    cursor: pointer;
    transition: background var(--transition);
    display: flex;
    flex-direction: column;
    gap: 4px;
}

.cal-cell:nth-child(7n) { border-right: none; }
.cal-cell:hover { background: var(--surface-alt); }
.cal-cell.other-month { opacity: 0.35; }

.cal-cell.today .cell-num {
    background: var(--accent);
    color: var(--accent-fg);
    border-radius: 50%;
    width: 26px;
    height: 26px;
    display: flex;
    align-items: center;
    justify-content: center;
}

.cal-cell.selected {
    background: var(--accent-glow);
    outline: 2px solid var(--accent);
    outline-offset: -2px;
}

.cell-num {
    font-size: 0.875rem;
    font-weight: 500;
    color: var(--text);
    width: 26px;
    height: 26px;
    display: flex;
    align-items: center;
    justify-content: center;
}

.cell-indicators {
    display: flex;
    align-items: center;
    gap: 3px;
    flex-wrap: wrap;
}

.event-dot {
    width: 7px;
    height: 7px;
    border-radius: 50%;
    flex-shrink: 0;
}

.event-dot.personal { background: var(--accent); }
.event-dot.dept     { background: #f59e0b; }

/* Значок пульса в ячейке */
.pulse-indicator {
    display: flex;
    align-items: center;
    gap: 2px;
    color: #10b981;
    flex-shrink: 0;
}

.pulse-count {
    font-size: 0.65rem;
    font-weight: 700;
    color: #10b981;
    line-height: 1;
}

/* ── Day panel ───────────────────────────────────────────────────────────── */
.day-panel {
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: var(--radius);
    padding: 16px;
    display: flex;
    flex-direction: column;
    gap: 10px;
}

.day-panel-header {
    display: flex;
    align-items: center;
    justify-content: space-between;
    font-weight: 600;
    color: var(--text);
    text-transform: capitalize;
}

.no-events {
    color: var(--text-muted);
    font-size: 0.875rem;
    padding: 8px 0;
}

.event-item {
    display: flex;
    align-items: center;
    gap: 12px;
    padding: 10px 12px;
    border-radius: var(--radius-sm);
    border-left: 3px solid var(--accent);
    background: var(--surface-alt);
}

.event-item.ev-dept    { border-left-color: #f59e0b; }
.event-item.ev-card    { border-left-color: #10b981; }

.ev-time {
    font-size: 0.85rem;
    font-weight: 600;
    color: var(--accent);
    min-width: 44px;
}

.ev-dept .ev-time { color: #f59e0b; }

/* Пульс-иконка задачи */
.ev-pulse-icon {
    display: flex;
    align-items: center;
    color: #10b981;
    min-width: 20px;
}

.ev-body { flex: 1; min-width: 0; }

.ev-title {
    font-size: 0.9rem;
    color: var(--text);
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
}

.ev-badge {
    font-size: 0.72rem;
    margin-top: 2px;
    display: flex;
    align-items: center;
    gap: 6px;
}

.dept-badge { color: #f59e0b; }
.card-badge { color: #10b981; }

.priority-tag {
    padding: 1px 5px;
    border-radius: 3px;
    font-size: 0.68rem;
    font-weight: 600;
}

.prio-high   { background: rgba(220, 38, 38, 0.15);  color: #dc2626; }
.prio-medium { background: rgba(245, 158, 11, 0.15); color: #f59e0b; }
.prio-low    { background: rgba(16, 185, 129, 0.15); color: #10b981; }

.ev-delete {
    background: none;
    border: none;
    cursor: pointer;
    color: var(--text-muted);
    padding: 4px;
    border-radius: 4px;
    transition: color var(--transition), background var(--transition);
    display: flex;
    align-items: center;
}

.ev-delete:hover {
    color: var(--danger);
    background: rgba(220, 38, 38, 0.1);
}

/* ── Buttons ─────────────────────────────────────────────────────────────── */
.btn-primary {
    background: var(--accent);
    color: var(--accent-fg);
    border: none;
    padding: 8px 16px;
    border-radius: var(--radius-sm);
    font-size: 0.875rem;
    font-weight: 500;
    cursor: pointer;
    transition: background var(--transition);
}

.btn-primary:hover:not(:disabled) { background: var(--accent-hover); }
.btn-primary:disabled { opacity: 0.6; cursor: not-allowed; }

.btn-outline {
    background: transparent;
    color: var(--text);
    border: 1px solid var(--border);
    padding: 8px 16px;
    border-radius: var(--radius-sm);
    font-size: 0.875rem;
    font-weight: 500;
    cursor: pointer;
    transition: background var(--transition);
}

.btn-outline:hover { background: var(--surface-alt); }

.btn-icon {
    background: none;
    border: none;
    cursor: pointer;
    color: var(--text-muted);
    padding: 4px;
    border-radius: 4px;
    display: flex;
    align-items: center;
    transition: color var(--transition);
}

.btn-icon:hover { color: var(--text); }

/* ── Modal ───────────────────────────────────────────────────────────────── */
.modal-backdrop {
    position: fixed;
    inset: 0;
    background: rgba(0, 0, 0, 0.45);
    display: flex;
    align-items: center;
    justify-content: center;
    z-index: 1000;
}

.modal {
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: var(--radius);
    width: 400px;
    max-width: 95vw;
    box-shadow: var(--shadow);
}

.modal-header {
    display: flex;
    align-items: center;
    justify-content: space-between;
    padding: 16px 20px;
    border-bottom: 1px solid var(--border);
}

.modal-header h3 {
    font-size: 1rem;
    font-weight: 600;
    color: var(--text);
}

.modal-body {
    padding: 20px;
    display: flex;
    flex-direction: column;
    gap: 12px;
}

.field-label {
    font-size: 0.8rem;
    font-weight: 500;
    color: var(--text-muted);
    margin-bottom: -6px;
}

.field-input {
    width: 100%;
    padding: 9px 12px;
    border: 1px solid var(--border);
    border-radius: var(--radius-sm);
    background: var(--surface-alt);
    color: var(--text);
    font-size: 0.875rem;
    outline: none;
    transition: border-color var(--transition);
}

.field-input:focus { border-color: var(--accent); }

.modal-footer {
    display: flex;
    justify-content: flex-end;
    gap: 8px;
    padding: 12px 20px 16px;
    border-top: 1px solid var(--border);
}

/* ══════════════════════════════════════════════════════════
   МОБАЙЛ (≤ 768px)
══════════════════════════════════════════════════════════ */
@media (max-width: 768px) {
    .calendar-root { padding: 10px 8px 16px; gap: 12px; }

    /* Хедер: вертикальный стек */
    .cal-header {
        flex-direction: column;
        align-items: flex-start;
        gap: 8px;
        padding: 10px 12px 8px 68px;
        min-height: auto;
    }
    .cal-legend { display: none; }
    .cal-today-label { font-size: 0.8rem; }

    /* Ячейки: компактнее */
    .cal-cell { min-height: 52px; padding: 4px; gap: 2px; }
    .cell-num { font-size: 0.75rem; width: 22px; height: 22px; }
    .cal-wday { font-size: 0.65rem; padding: 6px 0; }

    /* Точки событий меньше */
    .event-dot { width: 5px; height: 5px; }
    .cell-indicators { gap: 2px; }
    .pulse-indicator svg { width: 10px; height: 6px; }

    /* Сетка и панель дня — без паддинга */
    .cal-grid-wrap { margin: 0 8px; border-radius: var(--radius-sm); }
    .day-panel { margin: 8px 8px 16px; }
}
</style>
