<template>
    <div class="layout">
        <AppSidebar />

        <div class="board-root">

            <!-- ── Board Selection Menu ─────────────────────────── -->
            <div v-if="!activeBoard" class="board-menu">
                <div class="board-menu-header">
                    <h1 class="board-menu-title">{{ t('boards.title') }}</h1>
                    <button class="btn-primary" @click="showCreateBoard = true">
                        {{ t('boards.createBoard') }}
                    </button>
                </div>

                <div v-if="boards.length === 0" class="empty-state">
                    {{ t('boards.noBoards') }}
                </div>

                <div class="boards-grid">
                    <div
                        v-for="board in boards"
                        :key="board.board_id"
                        class="board-card"
                        @click="openBoard(board)"
                    >
                        <div class="board-card-name">{{ board.name }}</div>
                        <div class="board-card-meta">
                            {{ t('boards.memberCount', { count: board.member_ids.length }) }}
                            <span v-if="isUserAdmin(board)" class="badge-admin">{{ t('boards.admin') }}</span>
                        </div>
                    </div>
                </div>
            </div>

            <!-- ── Kanban Board View ────────────────────────────── -->
            <div v-else class="kanban-root">
                <div class="kanban-header">
                    <button class="btn-back" @click="backToMenu">
                        {{ t('boards.backToBoards') }}
                    </button>
                    <h2 class="kanban-title">{{ activeBoard.name }}</h2>
                    <div class="kanban-header-actions">
                        <!-- Фильтр по людям -->
                        <div class="filter-wrap">
                            <button class="btn-outline" :class="{ 'btn-active': filterActive }" @click="showFilter = !showFilter">
                                {{ t('boards.filterByPeople') }}
                                <span v-if="filterActive" class="filter-count">{{ selectedAssignees.length }}</span>
                            </button>
                            <template v-if="showFilter">
                                <div class="filter-backdrop" @click="showFilter = false"></div>
                                <div class="filter-pop">
                                    <label v-for="m in boardMembers" :key="m.employee_id" class="filter-opt">
                                        <input type="checkbox" :value="m.employee_id" v-model="selectedAssignees" />
                                        {{ m.full_name }}
                                    </label>
                                    <label v-if="hasUnassigned" class="filter-opt">
                                        <input type="checkbox" :value="UNASSIGNED" v-model="selectedAssignees" />
                                        {{ t('boards.unassigned') }}
                                    </label>
                                    <button v-if="filterActive" class="filter-reset" @click="selectedAssignees = []">
                                        {{ t('boards.resetFilter') }}
                                    </button>
                                </div>
                            </template>
                        </div>
                        <!-- Диаграмма Ганта (скрывается по желанию) -->
                        <button class="btn-outline" :class="{ 'btn-active': showGantt }" @click="toggleGantt">
                            {{ showGantt ? t('boards.ganttHide') : t('boards.ganttShow') }}
                        </button>
                        <button v-if="isCurrentUserAdmin" class="btn-outline" @click="openMembersModal">
                            {{ t('boards.members') }}
                        </button>
                        <button v-if="isCurrentUserAdmin" class="btn-outline" @click="showAddColumn = true">
                            {{ t('boards.addColumn') }}
                        </button>
                    </div>
                </div>

                <!-- ── Диаграмма Ганта по сотрудникам ── -->
                <div v-if="showGantt" class="gantt">
                    <div class="gantt-head">
                        <h3 class="gantt-title">{{ t('boards.ganttTitle') }}</h3>
                        <span class="gantt-hint">{{ t('boards.ganttHint') }}</span>
                    </div>
                    <div v-if="!ganttData.hasData" class="gantt-empty">{{ t('boards.ganttEmpty') }}</div>
                    <div v-else class="gantt-inner">
                        <div class="gantt-axis">
                            <div class="gantt-axis-spacer"></div>
                            <div class="gantt-axis-track">
                                <span v-for="(tk, i) in ganttData.ticks" :key="i"
                                      class="gantt-axis-label" :style="{ left: tk.left + '%' }">{{ tk.label }}</span>
                            </div>
                        </div>
                        <div class="gantt-row" v-for="row in ganttData.rows" :key="row.key">
                            <div class="gantt-rowhead">
                                <span class="gantt-name" :title="row.name">{{ row.name }}</span>
                                <span class="gantt-load" :class="'load-' + loadLevel(row.load)"
                                      :title="t('boards.workloadHint')">{{ row.load }}</span>
                            </div>
                            <div class="gantt-track">
                                <div v-for="(tk, i) in ganttData.ticks" :key="'g' + i"
                                     class="gantt-grid" :style="{ left: tk.left + '%' }"></div>
                                <div v-for="(bar, bi) in row.bars" :key="bi"
                                     class="gantt-bar"
                                     :class="['gp-' + bar.priority, { 'gantt-bar-nodeadline': bar.noDeadline, 'gantt-bar-overdue': bar.overdue }]"
                                     :style="{ left: bar.left + '%', width: bar.width + '%' }"
                                     :title="bar.tooltip"
                                     @click="openCardEdit(bar.card)">
                                    <span class="gantt-bar-label">{{ bar.title }}</span>
                                </div>
                            </div>
                        </div>
                    </div>
                </div>

                <div class="kanban-board" @dragover.prevent>
                    <div
                        v-for="column in sortedColumns"
                        :key="column.column_id"
                        class="kanban-column"
                        @dragover.prevent
                        @drop="onDropCard($event, column.column_id)"
                    >
                        <div class="column-header">
                            <span class="column-name">{{ column.name }}</span>
                            <div class="column-actions" v-if="isCurrentUserAdmin">
                                <button class="btn-icon" :title="t('boards.renameColumn')" @click="startRenameColumn(column)">
                                    <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M11 4H4a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2v-7"/><path d="M18.5 2.5a2.121 2.121 0 0 1 3 3L12 15l-4 1 1-4 9.5-9.5z"/></svg>
                                </button>
                                <button class="btn-icon danger" :title="t('boards.deleteColumn')" @click="deleteColumn(column)">
                                    <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polyline points="3 6 5 6 21 6"/><path d="M19 6l-1 14H6L5 6"/><path d="M10 11v6M14 11v6"/></svg>
                                </button>
                            </div>
                        </div>

                        <div class="column-cards">
                            <div
                                v-for="card in cardsForColumn(column.column_id)"
                                :key="card.card_id"
                                class="kanban-card"
                                :class="'priority-' + card.priority"
                                draggable="true"
                                @dragstart="onDragStart($event, card)"
                                @click="openCardEdit(card)"
                            >
                                <div class="card-title">{{ card.title }}</div>
                                <div class="card-meta">
                                    <span class="card-priority" :class="'p-' + card.priority">
                                        {{ priorityLabel(card.priority) }}
                                    </span>
                                    <span v-if="card.assignee_id" class="card-assignee">
                                        {{ memberName(card.assignee_id) }}
                                    </span>
                                    <span v-if="card.deadline" class="card-deadline">
                                        {{ formatDate(card.deadline) }}
                                    </span>
                                </div>
                            </div>
                        </div>

                        <button class="btn-add-card" @click="openCardCreate(column.column_id)">
                            {{ t('boards.addCard') }}
                        </button>
                    </div>
                </div>
            </div>

            <!-- ── Modal: Create Board ──────────────────────────── -->
            <div v-if="showCreateBoard" class="modal-overlay" @click.self="showCreateBoard = false">
                <div class="modal">
                    <h3 class="modal-title">{{ t('boards.createBoard') }}</h3>
                    <label class="field-label">{{ t('boards.boardName') }}</label>
                    <input v-model="newBoardName" class="field-input" :placeholder="t('boards.newBoardName')" />
                    <label class="field-label">{{ t('boards.members') }}</label>
                    <div class="employee-list">
                        <label v-for="emp in allEmployees" :key="emp.employee_id" class="emp-check">
                            <input type="checkbox" :value="emp.employee_id" v-model="newBoardMembers" />
                            {{ emp.full_name }}
                        </label>
                    </div>
                    <div class="modal-actions">
                        <button class="btn-secondary" @click="showCreateBoard = false">{{ t('common.cancel') }}</button>
                        <button class="btn-primary" @click="createBoard">{{ t('common.create') }}</button>
                    </div>
                </div>
            </div>

            <!-- ── Modal: Add Column ────────────────────────────── -->
            <div v-if="showAddColumn" class="modal-overlay" @click.self="showAddColumn = false">
                <div class="modal">
                    <h3 class="modal-title">{{ t('boards.newColumn') }}</h3>
                    <input v-model="newColumnName" class="field-input" :placeholder="t('boards.newColumn')" />
                    <div class="modal-actions">
                        <button class="btn-secondary" @click="showAddColumn = false">{{ t('common.cancel') }}</button>
                        <button class="btn-primary" @click="createColumn">{{ t('common.add') }}</button>
                    </div>
                </div>
            </div>

            <!-- ── Modal: Rename Column ─────────────────────────── -->
            <div v-if="renamingColumn" class="modal-overlay" @click.self="renamingColumn = null">
                <div class="modal">
                    <h3 class="modal-title">{{ t('boards.renameColumn') }}</h3>
                    <input v-model="renameColumnName" class="field-input" />
                    <div class="modal-actions">
                        <button class="btn-secondary" @click="renamingColumn = null">{{ t('common.cancel') }}</button>
                        <button class="btn-primary" @click="renameColumn">{{ t('common.save') }}</button>
                    </div>
                </div>
            </div>

            <!-- ── Modal: Manage Members ────────────────────────── -->
            <div v-if="showMembers" class="modal-overlay" @click.self="showMembers = false">
                <div class="modal">
                    <h3 class="modal-title">{{ t('boards.membersTitle') }}</h3>
                    <label class="field-label">{{ t('boards.members') }}</label>
                    <div class="employee-list">
                        <label v-for="emp in allEmployees" :key="emp.employee_id" class="emp-check">
                            <input type="checkbox" :value="emp.employee_id" v-model="editMemberIds"
                                   :disabled="emp.employee_id === session.userId" />
                            {{ emp.full_name }}
                            <span v-if="activeBoard && activeBoard.admin_ids.includes(emp.employee_id)" class="badge-admin">{{ t('boards.admin') }}</span>
                        </label>
                    </div>
                    <div class="modal-actions">
                        <button class="btn-secondary" @click="showMembers = false">{{ t('common.cancel') }}</button>
                        <button class="btn-primary" @click="saveMembers">{{ t('common.save') }}</button>
                    </div>
                </div>
            </div>

            <!-- ── Modal: Card Create / Edit ───────────────────── -->
            <div v-if="cardModal.show" class="modal-overlay" @click.self="cardModal.show = false">
                <div class="modal modal-card">
                    <h3 class="modal-title">{{ cardModal.isEdit ? t('boards.editCard') : t('boards.newCard') }}</h3>
                    <label class="field-label">{{ t('boards.cardTitle') }}</label>
                    <input v-model="cardModal.title" class="field-input" :placeholder="t('boards.cardTitle')" />
                    <label class="field-label">{{ t('common.edit') }}</label>
                    <textarea v-model="cardModal.description" class="field-textarea" :placeholder="t('boards.cardDescription')"></textarea>
                    <label class="field-label">{{ t('boards.priority') }}</label>
                    <select v-model="cardModal.priority" class="field-select">
                        <option value="low">{{ t('boards.priorityLow') }}</option>
                        <option value="medium">{{ t('boards.priorityMedium') }}</option>
                        <option value="high">{{ t('boards.priorityHigh') }}</option>
                    </select>
                    <label class="field-label">{{ t('boards.assignee') }}</label>
                    <select v-model="cardModal.assigneeId" class="field-select">
                        <option :value="0">{{ t('boards.notAssigned') }}</option>
                        <option v-for="m in boardMembers" :key="m.employee_id" :value="m.employee_id">
                            {{ m.full_name }}
                        </option>
                    </select>
                    <label class="field-label">{{ t('boards.deadline') }}</label>
                    <input v-model="cardModal.deadlineStr" type="date" class="field-input" />

                    <!-- Checklist (only for existing cards) -->
                    <div v-if="cardModal.isEdit" class="card-section">
                        <div class="card-section-title">
                            {{ t('boards.checklist') }}
                            <span class="card-section-counter" v-if="cardModal.checklistItems.length">
                                {{ doneItemsCount }} / {{ cardModal.checklistItems.length }}
                            </span>
                        </div>
                        <div class="checklist">
                            <div
                                v-for="item in cardModal.checklistItems"
                                :key="item.item_id"
                                class="checklist-item"
                                :class="{ done: item.is_done }"
                            >
                                <input
                                    type="checkbox"
                                    :checked="item.is_done"
                                    @change="toggleChecklistItem(item)"
                                />
                                <input
                                    v-if="cardModal.editingItemId === item.item_id"
                                    v-model="cardModal.editingItemText"
                                    class="field-input checklist-edit-input"
                                    @keydown.enter="saveChecklistItemEdit(item)"
                                    @keydown.esc="cardModal.editingItemId = null"
                                />
                                <span v-else class="checklist-text" @click="startEditChecklistItem(item)">
                                    {{ item.text }}
                                </span>
                                <div class="checklist-actions">
                                    <button
                                        v-if="cardModal.editingItemId === item.item_id"
                                        class="btn-icon"
                                        :title="t('common.save')"
                                        @click="saveChecklistItemEdit(item)"
                                    >✓</button>
                                    <button
                                        v-else
                                        class="btn-icon"
                                        :title="t('common.edit')"
                                        @click="startEditChecklistItem(item)"
                                    >
                                        <svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M11 4H4a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2v-7"/><path d="M18.5 2.5a2.121 2.121 0 0 1 3 3L12 15l-4 1 1-4 9.5-9.5z"/></svg>
                                    </button>
                                    <button class="btn-icon danger" :title="t('common.delete')" @click="deleteChecklistItem(item)">
                                        <svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polyline points="3 6 5 6 21 6"/><path d="M19 6l-1 14H6L5 6"/></svg>
                                    </button>
                                </div>
                            </div>
                        </div>
                        <div class="checklist-add">
                            <input
                                v-model="cardModal.newChecklistText"
                                class="field-input"
                                :placeholder="t('boards.checklistAdd')"
                                @keydown.enter="addChecklistItem"
                            />
                            <button class="btn-secondary" @click="addChecklistItem">{{ t('common.add') }}</button>
                        </div>
                    </div>

                    <!-- Comments (only for existing cards) -->
                    <div v-if="cardModal.isEdit" class="card-section">
                        <div class="card-section-title">{{ t('boards.comments') }}</div>
                        <div v-if="cardModal.comments.length === 0" class="card-section-empty">
                            {{ t('boards.commentEmpty') }}
                        </div>
                        <div v-else class="comments">
                            <div
                                v-for="comment in cardModal.comments"
                                :key="comment.comment_id"
                                class="comment"
                            >
                                <div class="comment-head">
                                    <span class="comment-author">{{ comment.author_name || ('#' + comment.author_id) }}</span>
                                    <span class="comment-time">
                                        {{ formatDateTime(comment.created_at) }}
                                        <span v-if="comment.edited_at" class="comment-edited">{{ t('common.edited') }}</span>
                                    </span>
                                </div>
                                <textarea
                                    v-if="cardModal.editingCommentId === comment.comment_id"
                                    v-model="cardModal.editingCommentText"
                                    class="field-textarea comment-edit-area"
                                />
                                <div v-else class="comment-text">{{ comment.text }}</div>
                                <div v-if="comment.author_id === session.userId" class="comment-actions">
                                    <template v-if="cardModal.editingCommentId === comment.comment_id">
                                        <button class="btn-secondary btn-sm" @click="cardModal.editingCommentId = null">{{ t('common.cancel') }}</button>
                                        <button class="btn-primary btn-sm" @click="saveCommentEdit(comment)">{{ t('common.save') }}</button>
                                    </template>
                                    <button v-else class="btn-icon" :title="t('common.edit')" @click="startEditComment(comment)">
                                        <svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M11 4H4a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2v-7"/><path d="M18.5 2.5a2.121 2.121 0 0 1 3 3L12 15l-4 1 1-4 9.5-9.5z"/></svg>
                                    </button>
                                </div>
                            </div>
                        </div>
                        <div class="comment-add">
                            <textarea
                                v-model="cardModal.newCommentText"
                                class="field-textarea"
                                :placeholder="t('boards.commentAdd')"
                            />
                            <button class="btn-primary btn-sm" @click="addComment">{{ t('common.send') }}</button>
                        </div>
                    </div>

                    <div class="modal-actions">
                        <button v-if="cardModal.isEdit" class="btn-danger" @click="deleteCard">{{ t('common.delete') }}</button>
                        <button class="btn-secondary" @click="cardModal.show = false">{{ t('common.cancel') }}</button>
                        <button class="btn-primary" @click="saveCard">{{ t('common.save') }}</button>
                    </div>
                </div>
            </div>

            <!-- ── Toast ────────────────────────────────────────── -->
            <div v-if="toast.show" :class="['toast', 'toast-' + toast.type]">
                {{ toast.message }}
            </div>
        </div>
    </div>
</template>

<script setup>
import { ref, computed, onMounted } from 'vue'
import { useI18n } from 'vue-i18n'
import { useSessionStore } from '@/stores/session'
import AppSidebar from '@/components/AppSidebar.vue'

import { getApiBase, apiFetch } from '@/api.js'

const apiBase = getApiBase()
const { t, locale } = useI18n()
const session = useSessionStore()

// ── State ─────────────────────────────────────────────────────────────────────
const boards        = ref([])
const activeBoard   = ref(null)
const columns       = ref([])
const cards         = ref([])
const boardMembers  = ref([])
const allEmployees  = ref([])

const showCreateBoard  = ref(false)
const newBoardName     = ref('')
const newBoardMembers  = ref([])

const showAddColumn  = ref(false)
const newColumnName  = ref('')

const renamingColumn   = ref(null)
const renameColumnName = ref('')

const showMembers   = ref(false)
const editMemberIds = ref([])

const cardModal = ref({
    show: false,
    isEdit: false,
    cardId: null,
    columnId: null,
    title: '',
    description: '',
    priority: 'medium',
    assigneeId: 0,
    deadlineStr: '',
    checklistItems: [],
    comments: [],
    newChecklistText: '',
    newCommentText: '',
    editingItemId: null,
    editingItemText: '',
    editingCommentId: null,
    editingCommentText: '',
})

const draggedCard = ref(null)

// ── Фильтр по людям и диаграмма Ганта ──
const UNASSIGNED = -1                 // ключ группы «Не назначено»
const showFilter = ref(false)
const selectedAssignees = ref([])     // employee_id[]; пусто = показать всех
const GANTT_KEY = 'pulse_board_gantt_visible'
const showGantt = ref(false)

const toast = ref({ show: false, message: '', type: 'success' })

// ── Computed ──────────────────────────────────────────────────────────────────
const sortedColumns = computed(() =>
    [...columns.value].sort((a, b) => a.position - b.position)
)

const isCurrentUserAdmin = computed(() => {
    if (!activeBoard.value) return false
    return activeBoard.value.admin_ids.includes(session.userId)
})

const doneItemsCount = computed(() =>
    cardModal.value.checklistItems.filter(item => item.is_done).length
)

// ── Фильтр по людям ──
const filterActive = computed(() => selectedAssignees.value.length > 0)

const hasUnassigned = computed(() => cards.value.some(c => !c.assignee_id))

function cardMatchesFilter(c) {
    if (!selectedAssignees.value.length) return true
    const a = c.assignee_id || 0
    if (a === 0) return selectedAssignees.value.includes(UNASSIGNED)
    return selectedAssignees.value.includes(a)
}

// ── Определение «завершённых» колонок (для метрики нагрузки) ──
const DONE_WORDS = ['выполнено', 'готово', 'завершено', 'закрыто', 'done', 'completed', 'complete', 'closed']
function isDoneColumn(col) {
    const n = (col?.name || '').trim().toLowerCase()
    return DONE_WORDS.some(w => n === w || n.includes(w))
}
const doneColumnIds = computed(() =>
    new Set(columns.value.filter(isDoneColumn).map(c => c.column_id))
)
function isCardActive(c) {
    return !doneColumnIds.value.has(c.column_id)
}

// ── Диаграмма Ганта: created_at → deadline, нагрузка = активные задачи ──
function loadLevel(n) {
    return n >= 5 ? 'high' : n >= 3 ? 'mid' : 'low'
}

function toggleGantt() {
    showGantt.value = !showGantt.value
    try { localStorage.setItem(GANTT_KEY, showGantt.value ? '1' : '0') } catch {}
}

const ganttData = computed(() => {
    const now = Math.floor(Date.now() / 1000)
    const visible = cards.value.filter(cardMatchesFilter)

    // Временной диапазон по всем видимым задачам
    let min = Infinity, max = -Infinity
    for (const c of visible) {
        const s = c.created_at || now
        const e = c.deadline ? c.deadline : Math.max(now, s)
        if (s < min) min = s
        if (e > max) max = e
    }
    if (!isFinite(min)) { min = now - 86400; max = now + 86400 }
    if (max <= min) max = min + 86400
    const pad = (max - min) * 0.03
    const dStart = min - pad
    const dEnd = max + pad
    const dSpan = dEnd - dStart || 1

    // Группировка по исполнителю
    const groups = new Map()
    for (const c of visible) {
        const key = c.assignee_id || UNASSIGNED
        if (!groups.has(key)) groups.set(key, [])
        groups.get(key).push(c)
    }
    const order = boardMembers.value.map(m => m.employee_id)
    const keys = [...groups.keys()].sort((a, b) => {
        if (a === UNASSIGNED) return 1
        if (b === UNASSIGNED) return -1
        return order.indexOf(a) - order.indexOf(b)
    })

    const rows = keys.map(key => {
        const list = groups.get(key)
        const bars = list.map(c => {
            const s = c.created_at || now
            const e = c.deadline ? c.deadline : Math.max(now, s)
            const overdue = !!c.deadline && c.deadline < now && isCardActive(c)
            return {
                card: c,
                title: c.title,
                priority: c.priority,
                noDeadline: !c.deadline,
                overdue,
                left: ((s - dStart) / dSpan) * 100,
                width: Math.max(((e - s) / dSpan) * 100, 1.5),
                tooltip: c.title + (c.deadline
                    ? ' · ' + formatDate(c.created_at) + ' → ' + formatDate(c.deadline)
                    : ' · ' + t('boards.noDeadline')),
            }
        }).sort((a, b) => a.left - b.left)
        return {
            key,
            name: key === UNASSIGNED ? t('boards.unassigned') : (memberName(key) || ('#' + key)),
            bars,
            load: list.filter(isCardActive).length,
        }
    })

    const ticks = []
    for (let i = 0; i <= 4; i++) {
        ticks.push({ left: (i / 4) * 100, label: formatDate(dStart + dSpan * (i / 4)) })
    }
    return { rows, ticks, hasData: visible.length > 0 }
})

// ── Init ──────────────────────────────────────────────────────────────────────
onMounted(async () => {
    try { showGantt.value = localStorage.getItem(GANTT_KEY) === '1' } catch {}
    await loadBoards()
    await loadAllEmployees()
})

async function loadBoards() {
    try {
        const res = await apiFetch(`${getApiBase()}/boards?user_id=${session.userId}`)
        const data = await res.json()
        boards.value = data.boards || []
    } catch {
        showToast(t('boards.loadError'), 'error')
    }
}

async function loadAllEmployees() {
    try {
        const res = await apiFetch(`${getApiBase()}/boards/employees`)
        const data = await res.json()
        allEmployees.value = data.employees || []
    } catch {}
}

async function openBoard(board) {
    try {
        const res = await apiFetch(`${getApiBase()}/boards/get?board_id=${board.board_id}&user_id=${session.userId}`)
        const data = await res.json()
        if (data.error) {
            showToast(data.error, 'error')
            return
        }
        activeBoard.value = data.board
        columns.value = data.columns || []
        cards.value = data.cards || []
        boardMembers.value = data.members || []
        selectedAssignees.value = []
        showFilter.value = false
    } catch {
        showToast(t('boards.loadError'), 'error')
    }
}

function backToMenu() {
    activeBoard.value = null
    columns.value = []
    cards.value = []
    boardMembers.value = []
    loadBoards()
}

// ── Board CRUD ─────────────────────────────────────────────────────────────────
async function createBoard() {
    if (!newBoardName.value.trim()) return

    const memberIds = [...new Set([session.userId, ...newBoardMembers.value])]
    const adminIds = [session.userId]

    try {
        const res = await apiFetch(`${getApiBase()}/boards/create`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                name: newBoardName.value.trim(),
                member_ids: memberIds,
                admin_ids: adminIds,
                creator_id: session.userId,
            }),
        })
        const data = await res.json()
        if (data.error) {
            showToast(data.error, 'error')
            return
        }
        showCreateBoard.value = false
        newBoardName.value = ''
        newBoardMembers.value = []
        await loadBoards()
        showToast(t('common.success'))
    } catch {
        showToast(t('boards.boardCreateError'), 'error')
    }
}

// ── Members management ────────────────────────────────────────────────────────
function openMembersModal() {
    if (!activeBoard.value) return
    editMemberIds.value = [...activeBoard.value.member_ids]
    showMembers.value = true
}

async function saveMembers() {
    if (!activeBoard.value) return
    const memberIds = [...new Set([session.userId, ...editMemberIds.value])]
    try {
        const res = await apiFetch(`${getApiBase()}/boards/update`, {
            method: 'PUT',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                board_id: activeBoard.value.board_id,
                name: activeBoard.value.name,
                member_ids: memberIds,
                admin_ids: activeBoard.value.admin_ids,
                user_id: session.userId,
            }),
        })
        const data = await res.json()
        if (data.error) {
            showToast(data.error, 'error')
            return
        }
        showMembers.value = false
        await openBoard(activeBoard.value)
        showToast(t('common.success'))
    } catch {
        showToast(t('common.error'), 'error')
    }
}

// ── Column CRUD ────────────────────────────────────────────────────────────────
async function createColumn() {
    if (!newColumnName.value.trim()) return
    try {
        const res = await apiFetch(`${getApiBase()}/boards/columns/create`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                board_id: activeBoard.value.board_id,
                name: newColumnName.value.trim(),
                user_id: session.userId,
            }),
        })
        const data = await res.json()
        if (data.error) {
            showToast(data.error, 'error')
            return
        }
        columns.value.push(data)
        showAddColumn.value = false
        newColumnName.value = ''
    } catch {
        showToast(t('common.error'), 'error')
    }
}

function startRenameColumn(column) {
    renamingColumn.value = column
    renameColumnName.value = column.name
}

async function renameColumn() {
    if (!renameColumnName.value.trim() || !renamingColumn.value) return
    try {
        const res = await apiFetch(`${getApiBase()}/boards/columns/update`, {
            method: 'PUT',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                column_id: renamingColumn.value.column_id,
                board_id: activeBoard.value.board_id,
                name: renameColumnName.value.trim(),
                user_id: session.userId,
            }),
        })
        const data = await res.json()
        if (data.error) {
            showToast(data.error, 'error')
            return
        }
        const idx = columns.value.findIndex(c => c.column_id === renamingColumn.value.column_id)
        if (idx !== -1) columns.value[idx] = data
        renamingColumn.value = null
    } catch {
        showToast(t('common.error'), 'error')
    }
}

async function deleteColumn(column) {
    if (!confirm(t('boards.deleteColumnConfirm'))) return
    try {
        await apiFetch(
            `${getApiBase()}/boards/columns/delete?column_id=${column.column_id}&board_id=${activeBoard.value.board_id}&user_id=${session.userId}`,
            { method: 'DELETE' }
        )
        columns.value = columns.value.filter(c => c.column_id !== column.column_id)
        cards.value = cards.value.filter(c => c.column_id !== column.column_id)
    } catch {
        showToast(t('common.error'), 'error')
    }
}

// ── Card CRUD ──────────────────────────────────────────────────────────────────
function emptyCardModal() {
    return {
        show: false,
        isEdit: false,
        cardId: null,
        columnId: null,
        title: '',
        description: '',
        priority: 'medium',
        assigneeId: 0,
        deadlineStr: '',
        checklistItems: [],
        comments: [],
        newChecklistText: '',
        newCommentText: '',
        editingItemId: null,
        editingItemText: '',
        editingCommentId: null,
        editingCommentText: '',
    }
}

function openCardCreate(columnId) {
    cardModal.value = { ...emptyCardModal(), show: true, columnId }
}

function openCardEdit(card) {
    cardModal.value = {
        ...emptyCardModal(),
        show: true,
        isEdit: true,
        cardId: card.card_id,
        columnId: card.column_id,
        title: card.title,
        description: card.description || '',
        priority: card.priority || 'medium',
        assigneeId: card.assignee_id || 0,
        deadlineStr: card.deadline ? new Date(card.deadline * 1000).toISOString().slice(0, 10) : '',
    }
    loadCardDetails(card.card_id)
}

async function loadCardDetails(cardId) {
    try {
        const res = await apiFetch(
            `${getApiBase()}/boards/cards/details?card_id=${cardId}&board_id=${activeBoard.value.board_id}&user_id=${session.userId}`
        )
        const data = await res.json()
        if (data.error) { showToast(data.error, 'error'); return }
        if (cardModal.value.cardId !== cardId) return
        cardModal.value.checklistItems = data.checklist?.items || []
        cardModal.value.comments = data.comments || []
    } catch {
        showToast(t('boards.loadDetailsError'), 'error')
    }
}

async function addChecklistItem() {
    const text = cardModal.value.newChecklistText.trim()
    if (!text) return
    try {
        const res = await apiFetch(`${apiBase}/boards/cards/checklist/items`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                card_id: cardModal.value.cardId,
                board_id: activeBoard.value.board_id,
                text,
                user_id: session.userId,
            }),
        })
        const data = await res.json()
        if (data.error) { showToast(data.error, 'error'); return }
        cardModal.value.checklistItems.push(data)
        cardModal.value.newChecklistText = ''
    } catch {
        showToast(t('boards.checklistAddError'), 'error')
    }
}

async function toggleChecklistItem(item) {
    await persistChecklistItem(item.item_id, item.text, !item.is_done)
}

function startEditChecklistItem(item) {
    cardModal.value.editingItemId = item.item_id
    cardModal.value.editingItemText = item.text
}

async function saveChecklistItemEdit(item) {
    const newText = cardModal.value.editingItemText.trim()
    if (!newText) return
    await persistChecklistItem(item.item_id, newText, item.is_done)
    cardModal.value.editingItemId = null
    cardModal.value.editingItemText = ''
}

async function persistChecklistItem(itemId, text, isDone) {
    try {
        const res = await apiFetch(`${apiBase}/boards/cards/checklist/items`, {
            method: 'PUT',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                item_id: itemId,
                card_id: cardModal.value.cardId,
                board_id: activeBoard.value.board_id,
                text,
                is_done: isDone,
                user_id: session.userId,
            }),
        })
        const data = await res.json()
        if (data.error) { showToast(data.error, 'error'); return }
        const idx = cardModal.value.checklistItems.findIndex(i => i.item_id === itemId)
        if (idx !== -1) cardModal.value.checklistItems[idx] = data
    } catch {
        showToast(t('boards.checklistUpdateError'), 'error')
    }
}

async function deleteChecklistItem(item) {
    if (!confirm(t('boards.checklistDeleteConfirm'))) return
    try {
        await apiFetch(
            `${getApiBase()}/boards/cards/checklist/items?item_id=${item.item_id}&card_id=${cardModal.value.cardId}&board_id=${activeBoard.value.board_id}&user_id=${session.userId}`,
            { method: 'DELETE' }
        )
        cardModal.value.checklistItems = cardModal.value.checklistItems.filter(
            i => i.item_id !== item.item_id
        )
    } catch {
        showToast(t('boards.checklistDeleteError'), 'error')
    }
}

async function addComment() {
    const text = cardModal.value.newCommentText.trim()
    if (!text) return
    try {
        const res = await apiFetch(`${apiBase}/boards/cards/comments`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                card_id: cardModal.value.cardId,
                board_id: activeBoard.value.board_id,
                text,
                user_id: session.userId,
            }),
        })
        const data = await res.json()
        if (data.error) { showToast(data.error, 'error'); return }
        cardModal.value.comments.push(data)
        cardModal.value.newCommentText = ''
    } catch {
        showToast(t('boards.commentAddError'), 'error')
    }
}

function startEditComment(comment) {
    cardModal.value.editingCommentId = comment.comment_id
    cardModal.value.editingCommentText = comment.text
}

async function saveCommentEdit(comment) {
    const newText = cardModal.value.editingCommentText.trim()
    if (!newText) return
    try {
        const res = await apiFetch(`${apiBase}/boards/cards/comments`, {
            method: 'PUT',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                comment_id: comment.comment_id,
                card_id: cardModal.value.cardId,
                board_id: activeBoard.value.board_id,
                text: newText,
                user_id: session.userId,
            }),
        })
        const data = await res.json()
        if (data.error) { showToast(data.error, 'error'); return }
        const idx = cardModal.value.comments.findIndex(c => c.comment_id === comment.comment_id)
        if (idx !== -1) cardModal.value.comments[idx] = data
        cardModal.value.editingCommentId = null
        cardModal.value.editingCommentText = ''
    } catch {
        showToast(t('boards.commentUpdateError'), 'error')
    }
}

function formatDateTime(epochSeconds) {
    if (!epochSeconds) return ''
    const tag = locale.value === 'en' ? 'en-US' : 'ru-RU'
    return new Date(epochSeconds * 1000).toLocaleString(tag)
}

async function saveCard() {
    if (!cardModal.value.title.trim()) return

    const deadlineTs = cardModal.value.deadlineStr
        ? Math.floor(new Date(cardModal.value.deadlineStr).getTime() / 1000)
        : 0

    if (cardModal.value.isEdit) {
        try {
            const res = await apiFetch(`${getApiBase()}/boards/cards/update`, {
                method: 'PUT',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({
                    card_id: cardModal.value.cardId,
                    board_id: activeBoard.value.board_id,
                    title: cardModal.value.title.trim(),
                    description: cardModal.value.description,
                    priority: cardModal.value.priority,
                    deadline: deadlineTs,
                    assignee_id: cardModal.value.assigneeId,
                    user_id: session.userId,
                }),
            })
            const data = await res.json()
            if (data.error) { showToast(data.error, 'error'); return }
            const idx = cards.value.findIndex(c => c.card_id === cardModal.value.cardId)
            if (idx !== -1) cards.value[idx] = data
            cardModal.value.show = false
        } catch {
            showToast(t('boards.cardSaveError'), 'error')
        }
    } else {
        try {
            const res = await apiFetch(`${getApiBase()}/boards/cards/create`, {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({
                    column_id: cardModal.value.columnId,
                    board_id: activeBoard.value.board_id,
                    title: cardModal.value.title.trim(),
                    description: cardModal.value.description,
                    priority: cardModal.value.priority,
                    deadline: deadlineTs,
                    assignee_id: cardModal.value.assigneeId,
                    creator_id: session.userId,
                }),
            })
            const data = await res.json()
            if (data.error) { showToast(data.error, 'error'); return }
            cards.value.push(data)
            cardModal.value.show = false
        } catch {
            showToast(t('boards.cardCreateError'), 'error')
        }
    }
}

async function deleteCard() {
    if (!confirm(t('boards.deleteCardConfirm'))) return
    try {
        await apiFetch(
            `${getApiBase()}/boards/cards/delete?card_id=${cardModal.value.cardId}&board_id=${activeBoard.value.board_id}&user_id=${session.userId}`,
            { method: 'DELETE' }
        )
        cards.value = cards.value.filter(c => c.card_id !== cardModal.value.cardId)
        cardModal.value.show = false
    } catch {
        showToast(t('boards.cardDeleteError'), 'error')
    }
}

// ── Drag & Drop ────────────────────────────────────────────────────────────────
function onDragStart(event, card) {
    draggedCard.value = card
    event.dataTransfer.effectAllowed = 'move'
}

async function onDropCard(event, targetColumnId) {
    event.preventDefault()
    const card = draggedCard.value
    if (!card || card.column_id === targetColumnId) return

    const cardsInTarget = cards.value.filter(c => c.column_id === targetColumnId)
    const newPosition = cardsInTarget.length

    try {
        const res = await apiFetch(`${getApiBase()}/boards/cards/move`, {
            method: 'PUT',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                card_id: card.card_id,
                board_id: activeBoard.value.board_id,
                new_column_id: targetColumnId,
                new_position: newPosition,
                user_id: session.userId,
            }),
        })
        const data = await res.json()
        if (data.error) { showToast(data.error, 'error'); return }
        const idx = cards.value.findIndex(c => c.card_id === card.card_id)
        if (idx !== -1) {
            cards.value[idx] = { ...cards.value[idx], column_id: targetColumnId, position: newPosition }
        }
    } catch {
        showToast(t('common.error'), 'error')
    }

    draggedCard.value = null
}

// ── Helpers ───────────────────────────────────────────────────────────────────
function cardsForColumn(columnId) {
    return cards.value
        .filter(c => c.column_id === columnId && cardMatchesFilter(c))
        .sort((a, b) => a.position - b.position)
}

function isUserAdmin(board) {
    return board.admin_ids.includes(session.userId)
}

function memberName(employeeId) {
    const m = boardMembers.value.find(m => m.employee_id === employeeId)
    return m ? m.full_name : ''
}

function priorityLabel(p) {
    return {
        low:    t('boards.priorityLow'),
        medium: t('boards.priorityMedium'),
        high:   t('boards.priorityHigh'),
    }[p] || p
}

function formatDate(ts) {
    if (!ts) return ''
    const tag = locale.value === 'en' ? 'en-US' : 'ru-RU'
    return new Date(ts * 1000).toLocaleDateString(tag, { day: 'numeric', month: 'short' })
}

function showToast(message, type = 'success') {
    toast.value = { show: true, message, type }
    setTimeout(() => { toast.value.show = false }, 3000)
}
</script>

<style scoped>
/* ── Layout ── */
.layout {
    display: flex;
    height: 100vh;
    height: 100dvh;
    overflow: hidden;
    background: var(--bg, #1a1b2e);
}

.board-root {
    flex: 1;
    display: flex;
    flex-direction: column;
    overflow: hidden;
    color: var(--text, #cdd6f4);
}

/* ── Board Selection Menu ── */
.board-menu {
    padding: 36px 40px;
    overflow-y: auto;
}

.board-menu-header {
    display: flex;
    align-items: center;
    justify-content: space-between;
    margin-bottom: 28px;
}

.board-menu-title {
    font-size: 1.5rem;
    font-weight: 600;
    color: var(--text, #cdd6f4);
    margin: 0;
}

.boards-grid {
    display: grid;
    grid-template-columns: repeat(auto-fill, minmax(220px, 1fr));
    gap: 16px;
}

.board-card {
    background: var(--surface, #1e1f33);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 12px;
    padding: 20px;
    cursor: pointer;
    transition: border-color 0.15s, transform 0.12s;
}

.board-card:hover {
    border-color: var(--accent, #7c3aed);
    transform: translateY(-2px);
}

.board-card-name {
    font-size: 1rem;
    font-weight: 600;
    margin-bottom: 8px;
}

.board-card-meta {
    font-size: 0.8rem;
    color: var(--text-muted, #888);
    display: flex;
    align-items: center;
    gap: 8px;
    flex-wrap: wrap;
}

.badge-admin {
    background: rgba(124, 58, 237, 0.2);
    color: var(--accent, #7c3aed);
    padding: 2px 7px;
    border-radius: 99px;
    font-size: 0.72rem;
}

/* ── Kanban ── */
.kanban-root {
    display: flex;
    flex-direction: column;
    height: 100%;
    overflow: hidden;
}

.kanban-header {
    display: flex;
    align-items: center;
    gap: 14px;
    padding: 16px 24px;
    border-bottom: 1px solid var(--border, #2a2a3d);
    flex-shrink: 0;
}

.kanban-title {
    font-size: 1.1rem;
    font-weight: 600;
    margin: 0;
    flex: 1;
}

.kanban-header-actions {
    display: flex;
    gap: 8px;
    align-items: center;
    flex-wrap: wrap;
}

.btn-outline.btn-active {
    border-color: var(--accent, #7c3aed);
    color: var(--accent, #7c3aed);
}

/* ── Фильтр по людям ── */
.filter-wrap {
    position: relative;
    display: inline-flex;
}

.filter-count {
    display: inline-block;
    min-width: 18px;
    text-align: center;
    margin-left: 6px;
    padding: 0 5px;
    border-radius: 99px;
    background: var(--accent, #7c3aed);
    color: #fff;
    font-size: 0.72rem;
    line-height: 18px;
}

.filter-backdrop {
    position: fixed;
    inset: 0;
    z-index: 40;
}

.filter-pop {
    position: absolute;
    top: calc(100% + 6px);
    right: 0;
    z-index: 50;
    min-width: 220px;
    max-height: 320px;
    overflow-y: auto;
    background: var(--surface, #1e1f33);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 10px;
    padding: 8px;
    box-shadow: 0 8px 28px rgba(0, 0, 0, 0.35);
}

.filter-opt {
    display: flex;
    align-items: center;
    gap: 8px;
    padding: 7px 8px;
    border-radius: 7px;
    font-size: 0.85rem;
    cursor: pointer;
}

.filter-opt:hover {
    background: rgba(124, 58, 237, 0.1);
}

.filter-opt input {
    accent-color: var(--accent, #7c3aed);
}

.filter-reset {
    width: 100%;
    margin-top: 6px;
    padding: 7px;
    border: none;
    border-top: 1px solid var(--border, #2a2a3d);
    background: transparent;
    color: var(--accent, #7c3aed);
    font-size: 0.82rem;
    cursor: pointer;
}

/* ── Диаграмма Ганта ── */
.gantt {
    flex-shrink: 0;
    margin: 0 24px 4px;
    padding: 14px 16px 18px;
    background: var(--surface, #1e1f33);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 12px;
    max-height: 42vh;
    overflow-y: auto;
}

.gantt-head {
    display: flex;
    align-items: baseline;
    gap: 12px;
    margin-bottom: 12px;
}

.gantt-title {
    font-size: 0.95rem;
    font-weight: 600;
    margin: 0;
}

.gantt-hint {
    font-size: 0.75rem;
    color: var(--text-muted, #888);
}

.gantt-empty {
    padding: 18px;
    text-align: center;
    color: var(--text-muted, #888);
    font-size: 0.85rem;
}

.gantt-axis,
.gantt-row {
    display: flex;
    align-items: stretch;
}

.gantt-axis {
    margin-bottom: 6px;
}

.gantt-axis-spacer {
    width: 160px;
    flex-shrink: 0;
}

.gantt-axis-track {
    position: relative;
    flex: 1;
    height: 16px;
}

.gantt-axis-label {
    position: absolute;
    transform: translateX(-50%);
    font-size: 0.7rem;
    color: var(--text-muted, #888);
    white-space: nowrap;
}

.gantt-axis-label:first-child { transform: translateX(0); }
.gantt-axis-label:last-child { transform: translateX(-100%); }

.gantt-row {
    align-items: center;
    padding: 4px 0;
}

.gantt-rowhead {
    width: 160px;
    flex-shrink: 0;
    display: flex;
    align-items: center;
    gap: 8px;
    padding-right: 10px;
}

.gantt-name {
    font-size: 0.82rem;
    white-space: nowrap;
    overflow: hidden;
    text-overflow: ellipsis;
}

.gantt-load {
    flex-shrink: 0;
    min-width: 22px;
    text-align: center;
    padding: 1px 6px;
    border-radius: 99px;
    font-size: 0.72rem;
    font-weight: 600;
}

.gantt-load.load-low { background: rgba(34, 197, 94, 0.18); color: #22c55e; }
.gantt-load.load-mid { background: rgba(245, 158, 11, 0.18); color: #f59e0b; }
.gantt-load.load-high { background: rgba(239, 68, 68, 0.18); color: #ef4444; }

.gantt-track {
    position: relative;
    flex: 1;
    height: 26px;
    background: rgba(255, 255, 255, 0.03);
    border-radius: 6px;
    overflow: hidden;
}

.gantt-grid {
    position: absolute;
    top: 0;
    bottom: 0;
    width: 1px;
    background: rgba(255, 255, 255, 0.06);
}

.gantt-bar {
    position: absolute;
    top: 4px;
    height: 18px;
    border-radius: 5px;
    display: flex;
    align-items: center;
    padding: 0 6px;
    cursor: pointer;
    overflow: hidden;
    box-sizing: border-box;
    transition: filter 0.12s;
}

.gantt-bar:hover { filter: brightness(1.15); }

.gantt-bar-label {
    font-size: 0.7rem;
    color: #fff;
    white-space: nowrap;
    overflow: hidden;
    text-overflow: ellipsis;
}

.gantt-bar.gp-high { background: #ef4444; }
.gantt-bar.gp-medium { background: #f59e0b; }
.gantt-bar.gp-low { background: #22c55e; }

.gantt-bar.gantt-bar-nodeadline {
    background: repeating-linear-gradient(45deg, #4b5563, #4b5563 6px, #5b6573 6px, #5b6573 12px);
}

.gantt-bar.gantt-bar-overdue {
    outline: 2px solid #ef4444;
    outline-offset: -2px;
}

.kanban-board {
    display: flex;
    gap: 16px;
    padding: 20px 24px;
    overflow-x: auto;
    flex: 1;
    align-items: flex-start;
}

/* ── Column ── */
.kanban-column {
    background: var(--surface, #1e1f33);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 12px;
    width: 280px;
    flex-shrink: 0;
    display: flex;
    flex-direction: column;
    max-height: calc(100vh - 120px);
}

.column-header {
    display: flex;
    align-items: center;
    justify-content: space-between;
    padding: 14px 16px 10px;
    border-bottom: 1px solid var(--border, #2a2a3d);
}

.column-name {
    font-size: 0.9rem;
    font-weight: 600;
    color: var(--text, #cdd6f4);
}

.column-actions {
    display: flex;
    gap: 4px;
}

.column-cards {
    display: flex;
    flex-direction: column;
    gap: 10px;
    padding: 12px;
    overflow-y: auto;
    flex: 1;
}

/* ── Card ── */
.kanban-card {
    background: var(--bg, #1a1b2e);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 8px;
    padding: 12px 14px;
    cursor: pointer;
    transition: border-color 0.15s, box-shadow 0.15s;
    border-left: 3px solid transparent;
}

.kanban-card:hover {
    border-color: var(--accent, #7c3aed);
    box-shadow: 0 2px 10px rgba(124, 58, 237, 0.15);
}

.kanban-card.priority-high { border-left-color: #ef4444; }
.kanban-card.priority-medium { border-left-color: #f59e0b; }
.kanban-card.priority-low { border-left-color: #22c55e; }

.card-title {
    font-size: 0.875rem;
    font-weight: 500;
    margin-bottom: 8px;
    line-height: 1.4;
}

.card-meta {
    display: flex;
    align-items: center;
    gap: 8px;
    flex-wrap: wrap;
}

.card-priority {
    font-size: 0.7rem;
    padding: 2px 7px;
    border-radius: 99px;
    font-weight: 500;
}

.p-high { background: rgba(239, 68, 68, 0.15); color: #ef4444; }
.p-medium { background: rgba(245, 158, 11, 0.15); color: #f59e0b; }
.p-low { background: rgba(34, 197, 94, 0.15); color: #22c55e; }

.card-assignee {
    font-size: 0.72rem;
    color: var(--text-muted, #888);
    white-space: nowrap;
    overflow: hidden;
    text-overflow: ellipsis;
    max-width: 100px;
}

.card-deadline {
    font-size: 0.7rem;
    color: var(--text-muted, #888);
}

.btn-add-card {
    width: 100%;
    padding: 10px;
    border: none;
    border-top: 1px solid var(--border, #2a2a3d);
    background: transparent;
    color: var(--text-muted, #888);
    cursor: pointer;
    font-size: 0.875rem;
    text-align: center;
    border-radius: 0 0 12px 12px;
    transition: background 0.15s, color 0.15s;
    flex-shrink: 0;
}

.btn-add-card:hover {
    background: rgba(255, 255, 255, 0.05);
    color: var(--text, #cdd6f4);
}

/* ── Buttons ── */
.btn-primary {
    padding: 8px 18px;
    background: var(--accent, #7c3aed);
    color: white;
    border: none;
    border-radius: 8px;
    cursor: pointer;
    font-size: 0.875rem;
    font-weight: 500;
    transition: opacity 0.15s;
}

.btn-primary:hover { opacity: 0.85; }

.btn-secondary {
    padding: 8px 18px;
    background: transparent;
    color: var(--text, #cdd6f4);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 8px;
    cursor: pointer;
    font-size: 0.875rem;
    transition: background 0.15s;
}

.btn-secondary:hover { background: rgba(255, 255, 255, 0.06); }

.btn-outline {
    padding: 7px 14px;
    background: transparent;
    color: var(--text, #cdd6f4);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 7px;
    cursor: pointer;
    font-size: 0.85rem;
    transition: border-color 0.15s, background 0.15s;
}

.btn-outline:hover {
    border-color: var(--accent, #7c3aed);
    background: rgba(124, 58, 237, 0.08);
}

.btn-back {
    padding: 7px 14px;
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 7px;
    background: transparent;
    color: var(--text-muted, #888);
    cursor: pointer;
    font-size: 0.875rem;
    transition: color 0.15s, border-color 0.15s;
}

.btn-back:hover {
    color: var(--text, #cdd6f4);
    border-color: var(--text-muted, #888);
}

.btn-icon {
    width: 26px;
    height: 26px;
    border: none;
    background: transparent;
    color: var(--text-muted, #888);
    cursor: pointer;
    border-radius: 5px;
    display: flex;
    align-items: center;
    justify-content: center;
    transition: background 0.15s, color 0.15s;
}

.btn-icon:hover {
    background: rgba(255, 255, 255, 0.08);
    color: var(--text, #cdd6f4);
}

.btn-icon.danger:hover {
    background: rgba(239, 68, 68, 0.15);
    color: #ef4444;
}

.btn-danger {
    padding: 8px 18px;
    background: rgba(239, 68, 68, 0.15);
    color: #ef4444;
    border: 1px solid rgba(239, 68, 68, 0.3);
    border-radius: 8px;
    cursor: pointer;
    font-size: 0.875rem;
    transition: background 0.15s;
}

.btn-danger:hover { background: rgba(239, 68, 68, 0.25); }

/* ── Modals ── */
.modal-overlay {
    position: fixed;
    inset: 0;
    background: rgba(0, 0, 0, 0.6);
    display: flex;
    align-items: center;
    justify-content: center;
    z-index: 100;
}

.modal {
    background: var(--surface, #1e1f33);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 14px;
    padding: 28px 32px;
    min-width: 360px;
    max-width: 520px;
    width: 100%;
    display: flex;
    flex-direction: column;
    gap: 12px;
}

.modal-card {
    max-height: 90vh;
    overflow-y: auto;
}

.modal-title {
    font-size: 1rem;
    font-weight: 600;
    margin: 0 0 4px;
    color: var(--text, #cdd6f4);
}

.modal-actions {
    display: flex;
    gap: 10px;
    justify-content: flex-end;
    margin-top: 8px;
}

/* ── Card sections (checklist & comments) ── */
.card-section {
    margin-top: 12px;
    padding-top: 12px;
    border-top: 1px solid var(--border, #2a2a2e);
    display: flex;
    flex-direction: column;
    gap: 8px;
}

.card-section-title {
    font-size: 0.85rem;
    font-weight: 600;
    color: var(--text, #cdd6f4);
    display: flex;
    align-items: center;
    gap: 8px;
}

.card-section-counter {
    font-size: 0.75rem;
    color: var(--text-muted);
    font-weight: 500;
}

.card-section-empty {
    font-size: 0.8rem;
    color: var(--text-muted);
    font-style: italic;
}

.checklist {
    display: flex;
    flex-direction: column;
    gap: 4px;
}

.checklist-item {
    display: flex;
    align-items: center;
    gap: 8px;
    padding: 6px 4px;
    border-radius: 6px;
    transition: background 0.15s;
}

.checklist-item:hover {
    background: var(--surface-alt);
}

.checklist-item.done .checklist-text {
    text-decoration: line-through;
    color: var(--text-muted);
}

.checklist-text {
    flex: 1;
    font-size: 0.875rem;
    color: var(--text);
    cursor: text;
    word-break: break-word;
}

.checklist-edit-input {
    flex: 1;
}

.checklist-actions {
    display: flex;
    gap: 4px;
    flex-shrink: 0;
}

.checklist-add {
    display: flex;
    gap: 8px;
    margin-top: 4px;
}

.checklist-add .field-input {
    flex: 1;
}

.comments {
    display: flex;
    flex-direction: column;
    gap: 10px;
}

.comment {
    background: var(--surface-alt);
    border: 1px solid var(--border);
    border-radius: 8px;
    padding: 8px 10px;
}

.comment-head {
    display: flex;
    justify-content: space-between;
    align-items: baseline;
    margin-bottom: 4px;
    gap: 8px;
}

.comment-author {
    font-size: 0.8rem;
    font-weight: 600;
    color: var(--accent);
}

.comment-time {
    font-size: 0.7rem;
    color: var(--text-muted);
}

.comment-edited {
    margin-left: 4px;
    font-style: italic;
}

.comment-text {
    font-size: 0.875rem;
    color: var(--text);
    white-space: pre-wrap;
    word-break: break-word;
}

.comment-edit-area {
    width: 100%;
    min-height: 60px;
}

.comment-actions {
    display: flex;
    gap: 6px;
    justify-content: flex-end;
    margin-top: 6px;
}

.comment-add {
    display: flex;
    flex-direction: column;
    gap: 6px;
    margin-top: 4px;
}

.comment-add .field-textarea {
    min-height: 50px;
}

.comment-add .btn-primary {
    align-self: flex-end;
}

.btn-sm {
    padding: 4px 10px;
    font-size: 0.8rem;
}

/* ── Form Fields ── */
.field-label {
    font-size: 0.8rem;
    color: var(--text-muted, #888);
    margin-bottom: 2px;
}

.field-input,
.field-select,
.field-textarea {
    width: 100%;
    padding: 9px 12px;
    background: var(--bg, #1a1b2e);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 8px;
    color: var(--text, #cdd6f4);
    font-size: 0.875rem;
    outline: none;
    box-sizing: border-box;
    transition: border-color 0.15s;
}

.field-input:focus,
.field-select:focus,
.field-textarea:focus {
    border-color: var(--accent, #7c3aed);
}

.field-textarea {
    min-height: 80px;
    resize: vertical;
    font-family: inherit;
}

.field-select option {
    background: var(--surface, #1e1f33);
}

.employee-list {
    display: flex;
    flex-direction: column;
    gap: 6px;
    max-height: 200px;
    overflow-y: auto;
    padding: 8px;
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 8px;
    background: var(--bg, #1a1b2e);
}

.emp-check {
    display: flex;
    align-items: center;
    gap: 8px;
    font-size: 0.875rem;
    cursor: pointer;
    padding: 3px 0;
}

.emp-check input[type="checkbox"] {
    accent-color: var(--accent, #7c3aed);
}

/* ── Empty ── */
.empty-state {
    text-align: center;
    color: var(--text-muted, #888);
    padding: 60px 0;
    font-size: 0.95rem;
}

/* ── Toast ── */
.toast {
    position: fixed;
    bottom: 24px;
    right: 24px;
    padding: 12px 20px;
    border-radius: 10px;
    font-size: 0.875rem;
    z-index: 200;
    animation: fadeIn 0.2s ease;
}

.toast-success { background: #22c55e; color: white; }
.toast-error   { background: #ef4444; color: white; }

@keyframes fadeIn {
    from { opacity: 0; transform: translateY(8px); }
    to   { opacity: 1; transform: translateY(0); }
}

/* ══════════════════════════════════════════════════════════
   МОБАЙЛ (≤ 768px)
══════════════════════════════════════════════════════════ */
@media (max-width: 768px) {
    /* Заголовок меню досок */
    .board-menu-header {
        flex-direction: column;
        align-items: flex-start;
        gap: 12px;
        padding: 14px 16px 14px 68px;
    }
    .board-menu-header h1 { font-size: 1.3rem; }

    /* Сетка досок: 1 колонка */
    .boards-grid {
        grid-template-columns: 1fr;
        padding: 0 16px 16px;
    }

    /* Kanban: горизонтальный скролл */
    .kanban-header {
        padding: 14px 16px;
        gap: 8px;
    }
    .kanban-title { font-size: 1rem; }

    .kanban-board {
        overflow-x: auto;
        padding: 0 16px 20px;
        gap: 12px;
        /* Останавливаем вертикальный скролл при горизонтальном свайпе */
        scroll-snap-type: x mandatory;
        -webkit-overflow-scrolling: touch;
    }

    .kanban-column {
        min-width: calc(100vw - 80px);
        max-width: calc(100vw - 80px);
        scroll-snap-align: start;
        flex-shrink: 0;
    }

    /* Модалки на всю ширину */
    .modal {
        min-width: unset;
        margin: 16px;
        width: calc(100% - 32px);
    }
}
</style>
