<template>
    <div class="layout">
        <AppSidebar />

        <div class="board-root">

            <!-- ── Board Selection Menu ─────────────────────────── -->
            <div v-if="!activeBoard" class="board-menu">
                <div class="board-menu-header">
                    <h1 class="board-menu-title">Доски задач</h1>
                    <button class="btn-primary" @click="showCreateBoard = true">
                        Создать доску
                    </button>
                </div>

                <div v-if="boards.length === 0" class="empty-state">
                    Нет доступных досок. Создайте первую!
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
                            {{ board.member_ids.length }} участников
                            <span v-if="isUserAdmin(board)" class="badge-admin">Администратор</span>
                        </div>
                    </div>
                </div>
            </div>

            <!-- ── Kanban Board View ────────────────────────────── -->
            <div v-else class="kanban-root">
                <div class="kanban-header">
                    <button class="btn-back" @click="backToMenu">
                        Все доски
                    </button>
                    <h2 class="kanban-title">{{ activeBoard.name }}</h2>
                    <div class="kanban-header-actions" v-if="isCurrentUserAdmin">
                        <button class="btn-outline" @click="showAddColumn = true">
                            + Колонка
                        </button>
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
                                <button class="btn-icon" title="Переименовать" @click="startRenameColumn(column)">
                                    <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M11 4H4a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2v-7"/><path d="M18.5 2.5a2.121 2.121 0 0 1 3 3L12 15l-4 1 1-4 9.5-9.5z"/></svg>
                                </button>
                                <button class="btn-icon danger" title="Удалить колонку" @click="deleteColumn(column)">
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
                            + Задача
                        </button>
                    </div>
                </div>
            </div>

            <!-- ── Modal: Create Board ──────────────────────────── -->
            <div v-if="showCreateBoard" class="modal-overlay" @click.self="showCreateBoard = false">
                <div class="modal">
                    <h3 class="modal-title">Создать доску</h3>
                    <label class="field-label">Название</label>
                    <input v-model="newBoardName" class="field-input" placeholder="Название доски" />
                    <label class="field-label">Участники</label>
                    <div class="employee-list">
                        <label v-for="emp in allEmployees" :key="emp.employee_id" class="emp-check">
                            <input type="checkbox" :value="emp.employee_id" v-model="newBoardMembers" />
                            {{ emp.full_name }}
                        </label>
                    </div>
                    <div class="modal-actions">
                        <button class="btn-secondary" @click="showCreateBoard = false">Отмена</button>
                        <button class="btn-primary" @click="createBoard">Создать</button>
                    </div>
                </div>
            </div>

            <!-- ── Modal: Add Column ────────────────────────────── -->
            <div v-if="showAddColumn" class="modal-overlay" @click.self="showAddColumn = false">
                <div class="modal">
                    <h3 class="modal-title">Новая колонка</h3>
                    <input v-model="newColumnName" class="field-input" placeholder="Название колонки" />
                    <div class="modal-actions">
                        <button class="btn-secondary" @click="showAddColumn = false">Отмена</button>
                        <button class="btn-primary" @click="createColumn">Добавить</button>
                    </div>
                </div>
            </div>

            <!-- ── Modal: Rename Column ─────────────────────────── -->
            <div v-if="renamingColumn" class="modal-overlay" @click.self="renamingColumn = null">
                <div class="modal">
                    <h3 class="modal-title">Переименовать колонку</h3>
                    <input v-model="renameColumnName" class="field-input" />
                    <div class="modal-actions">
                        <button class="btn-secondary" @click="renamingColumn = null">Отмена</button>
                        <button class="btn-primary" @click="renameColumn">Сохранить</button>
                    </div>
                </div>
            </div>

            <!-- ── Modal: Card Create / Edit ───────────────────── -->
            <div v-if="cardModal.show" class="modal-overlay" @click.self="cardModal.show = false">
                <div class="modal modal-card">
                    <h3 class="modal-title">{{ cardModal.isEdit ? 'Редактировать задачу' : 'Новая задача' }}</h3>
                    <label class="field-label">Название</label>
                    <input v-model="cardModal.title" class="field-input" placeholder="Название задачи" />
                    <label class="field-label">Описание</label>
                    <textarea v-model="cardModal.description" class="field-textarea" placeholder="Описание..."></textarea>
                    <label class="field-label">Приоритет</label>
                    <select v-model="cardModal.priority" class="field-select">
                        <option value="low">Низкий</option>
                        <option value="medium">Средний</option>
                        <option value="high">Высокий</option>
                    </select>
                    <label class="field-label">Исполнитель</label>
                    <select v-model="cardModal.assigneeId" class="field-select">
                        <option :value="0">Не назначен</option>
                        <option v-for="m in boardMembers" :key="m.employee_id" :value="m.employee_id">
                            {{ m.full_name }}
                        </option>
                    </select>
                    <label class="field-label">Срок</label>
                    <input v-model="cardModal.deadlineStr" type="date" class="field-input" />
                    <div class="modal-actions">
                        <button v-if="cardModal.isEdit" class="btn-danger" @click="deleteCard">Удалить</button>
                        <button class="btn-secondary" @click="cardModal.show = false">Отмена</button>
                        <button class="btn-primary" @click="saveCard">Сохранить</button>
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
import { useSessionStore } from '@/stores/session'
import AppSidebar from '@/components/AppSidebar.vue'

import { API_BASE } from '@/api.js'
const session = useSessionStore()
const apiBase = API_BASE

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
})

const draggedCard = ref(null)

const toast = ref({ show: false, message: '', type: 'success' })

// ── Computed ──────────────────────────────────────────────────────────────────
const sortedColumns = computed(() =>
    [...columns.value].sort((a, b) => a.position - b.position)
)

const isCurrentUserAdmin = computed(() => {
    if (!activeBoard.value) return false
    return activeBoard.value.admin_ids.includes(session.userId)
})

// ── Init ──────────────────────────────────────────────────────────────────────
onMounted(async () => {
    await loadBoards()
    await loadAllEmployees()
})

async function loadBoards() {
    try {
        const res = await fetch(`${apiBase}/boards?user_id=${session.userId}`)
        const data = await res.json()
        boards.value = data.boards || []
    } catch {
        showToast('Ошибка загрузки досок', 'error')
    }
}

async function loadAllEmployees() {
    try {
        const res = await fetch(`${apiBase}/boards/employees`)
        const data = await res.json()
        allEmployees.value = data.employees || []
    } catch {}
}

async function openBoard(board) {
    try {
        const res = await fetch(`${apiBase}/boards/get?board_id=${board.board_id}&user_id=${session.userId}`)
        const data = await res.json()
        if (data.error) {
            showToast(data.error, 'error')
            return
        }
        activeBoard.value = data.board
        columns.value = data.columns || []
        cards.value = data.cards || []
        boardMembers.value = data.members || []
    } catch {
        showToast('Ошибка загрузки доски', 'error')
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
        const res = await fetch(`${apiBase}/boards/create`, {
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
        showToast('Доска создана')
    } catch {
        showToast('Ошибка создания доски', 'error')
    }
}

// ── Column CRUD ────────────────────────────────────────────────────────────────
async function createColumn() {
    if (!newColumnName.value.trim()) return
    try {
        const res = await fetch(`${apiBase}/boards/columns/create`, {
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
        showToast('Ошибка создания колонки', 'error')
    }
}

function startRenameColumn(column) {
    renamingColumn.value = column
    renameColumnName.value = column.name
}

async function renameColumn() {
    if (!renameColumnName.value.trim() || !renamingColumn.value) return
    try {
        const res = await fetch(`${apiBase}/boards/columns/update`, {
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
        showToast('Ошибка переименования', 'error')
    }
}

async function deleteColumn(column) {
    if (!confirm(`Удалить колонку "${column.name}"? Все задачи будут удалены.`)) return
    try {
        await fetch(
            `${apiBase}/boards/columns/delete?column_id=${column.column_id}&board_id=${activeBoard.value.board_id}&user_id=${session.userId}`,
            { method: 'DELETE' }
        )
        columns.value = columns.value.filter(c => c.column_id !== column.column_id)
        cards.value = cards.value.filter(c => c.column_id !== column.column_id)
    } catch {
        showToast('Ошибка удаления колонки', 'error')
    }
}

// ── Card CRUD ──────────────────────────────────────────────────────────────────
function openCardCreate(columnId) {
    cardModal.value = {
        show: true,
        isEdit: false,
        cardId: null,
        columnId,
        title: '',
        description: '',
        priority: 'medium',
        assigneeId: 0,
        deadlineStr: '',
    }
}

function openCardEdit(card) {
    cardModal.value = {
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
}

async function saveCard() {
    if (!cardModal.value.title.trim()) return

    const deadlineTs = cardModal.value.deadlineStr
        ? Math.floor(new Date(cardModal.value.deadlineStr).getTime() / 1000)
        : 0

    if (cardModal.value.isEdit) {
        try {
            const res = await fetch(`${apiBase}/boards/cards/update`, {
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
            showToast('Ошибка сохранения задачи', 'error')
        }
    } else {
        try {
            const res = await fetch(`${apiBase}/boards/cards/create`, {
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
            showToast('Ошибка создания задачи', 'error')
        }
    }
}

async function deleteCard() {
    if (!confirm('Удалить задачу?')) return
    try {
        await fetch(
            `${apiBase}/boards/cards/delete?card_id=${cardModal.value.cardId}&board_id=${activeBoard.value.board_id}&user_id=${session.userId}`,
            { method: 'DELETE' }
        )
        cards.value = cards.value.filter(c => c.card_id !== cardModal.value.cardId)
        cardModal.value.show = false
    } catch {
        showToast('Ошибка удаления задачи', 'error')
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
        const res = await fetch(`${apiBase}/boards/cards/move`, {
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
        showToast('Ошибка перемещения задачи', 'error')
    }

    draggedCard.value = null
}

// ── Helpers ───────────────────────────────────────────────────────────────────
function cardsForColumn(columnId) {
    return cards.value
        .filter(c => c.column_id === columnId)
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
    return { low: 'Низкий', medium: 'Средний', high: 'Высокий' }[p] || p
}

function formatDate(ts) {
    if (!ts) return ''
    return new Date(ts * 1000).toLocaleDateString('ru-RU', { day: 'numeric', month: 'short' })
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
