'use strict';

// messenger.js — логика мессенджера.
// Зависит от ../cache/session.js (подключён в HTML до этого скрипта).

const API_BASE = 'http://localhost:50501/api/v1';
const POLL_INTERVAL = 3000;

// Список чатов (до появления API для их загрузки)
const CHATS = [
    { id: 1, name: 'Общий чат', initials: 'ОЧ' },
    { id: 2, name: 'Отдел разработки', initials: 'ОР' },
    { id: 3, name: 'Маркетинг', initials: 'МК' },
];

// ── Состояние ────────────────────────────────────────────────────────────────
let currentChatId = CHATS[0].id;
let selectedFile = null;
let lastMessageId = 0;
let lastRenderedDate = null;
let pollTimer = null;

// ── DOM-ссылки (заполняются в DOMContentLoaded) ───────────────────────────────
let chatBody, msgText, sendBtn, attachBtn, fileInput, filePreview, toast, chatTitle,
    chatHeaderAvatar, chatList;

// ── Инициализация ─────────────────────────────────────────────────────────────
document.addEventListener('DOMContentLoaded', () => {
    // Проверяем авторизацию — перенаправляем на страницу входа, если не авторизован
    if (!Session.getUserId()) {
        window.location.href = '../authorisation/authorisation.html';
        return;
    }

    // Захватываем DOM-элементы только после того, как DOM готов
    chatBody = document.getElementById('chatBody');
    msgText = document.getElementById('msgText');
    sendBtn = document.getElementById('sendBtn');
    attachBtn = document.getElementById('attachBtn');
    fileInput = document.getElementById('fileInput');
    filePreview = document.getElementById('filePreview');
    toast = document.getElementById('toast');
    chatTitle = document.getElementById('chatTitle');
    chatHeaderAvatar = document.getElementById('chatHeaderAvatar');
    chatList = document.getElementById('chatList');

    buildChatList();
    bindEvents();
    startPolling();
});

// ── Список чатов ──────────────────────────────────────────────────────────────
function buildChatList() {
    chatList.innerHTML = '';
    for (const chat of CHATS) {
        const item = document.createElement('div');
        item.className = 'chat-item' + (chat.id === currentChatId ? ' active' : '');
        item.id = 'chatItem' + chat.id;
        item.innerHTML = `
            <div class="chat-avatar">${escHtml(chat.initials)}</div>
            <div class="chat-info">
                <div class="chat-name">${escHtml(chat.name)}</div>
                <div class="chat-preview" id="chatPreview${chat.id}">...</div>
            </div>`;
        item.addEventListener('click', () => selectChat(chat.id, chat.name, chat.initials));
        chatList.appendChild(item);
    }
}

// ── Поиск по чатам ────────────────────────────────────────────────────────────
document.addEventListener('DOMContentLoaded', () => {
    const searchInput = document.getElementById('chatSearch');
    if (searchInput) {
        searchInput.addEventListener('input', () => {
            const query = searchInput.value.trim().toLowerCase();
            document.querySelectorAll('.chat-item').forEach(el => {
                const name = el.querySelector('.chat-name')?.textContent.toLowerCase() || '';
                el.style.display = name.includes(query) ? '' : 'none';
            });
        });
    }
});

// ── Привязка событий ─────────────────────────────────────────────────────────
function bindEvents() {
    // Автоматическое растяжение textarea
    msgText.addEventListener('input', () => {
        msgText.style.height = 'auto';
        msgText.style.height = Math.min(msgText.scrollHeight, 140) + 'px';
    });

    // Прикрепление файла
    attachBtn.addEventListener('click', () => fileInput.click());
    fileInput.addEventListener('change', onFileChange);

    // Отправка по Enter (без Shift)
    msgText.addEventListener('keydown', (e) => {
        if (e.key === 'Enter' && !e.shiftKey) {
            e.preventDefault();
            sendMessage();
        }
    });

    sendBtn.addEventListener('click', sendMessage);
}

// ── Выбор чата ────────────────────────────────────────────────────────────────
function selectChat(chatId, name, initials) {
    if (chatId === currentChatId) { return; }

    document.querySelectorAll('.chat-item').forEach(el => el.classList.remove('active'));
    const item = document.getElementById('chatItem' + chatId);
    if (item) { item.classList.add('active'); }

    currentChatId = chatId;
    lastMessageId = 0;
    lastRenderedDate = null;

    if (chatTitle) { chatTitle.textContent = name; }
    if (chatHeaderAvatar) { chatHeaderAvatar.textContent = initials || name.slice(0, 2).toUpperCase(); }

    chatBody.innerHTML = '';
    showEmpty();
    startPolling();
}

function showEmpty() {
    const existing = document.getElementById('emptyState');
    if (existing) { return; }
    const div = document.createElement('div');
    div.className = 'empty-state';
    div.id = 'emptyState';
    div.innerHTML = `
        <svg viewBox="0 0 24 24" fill="none" stroke="currentColor"
             stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round">
            <path d="M21 15a2 2 0 01-2 2H7l-4 4V5a2 2 0 012-2h14a2 2 0 012 2z"/>
        </svg>
        <p>Нет сообщений.<br>Начните диалог!</p>`;
    chatBody.appendChild(div);
}

// ── Файл ─────────────────────────────────────────────────────────────────────
function onFileChange() {
    const file = fileInput.files[0];
    fileInput.value = '';
    if (!file) { return; }
    if (file.name.length > 1024) { showToast('Имя файла слишком длинное'); return; }
    selectedFile = file;
    renderFilePreview();
}

function renderFilePreview() {
    if (!filePreview) { return; }
    if (!selectedFile) { filePreview.innerHTML = ''; return; }
    filePreview.innerHTML =
        `<div class="file-tag">📄 ${escHtml(selectedFile.name)}<button id="removeFile">×</button></div>`;
    document.getElementById('removeFile').addEventListener('click', () => {
        selectedFile = null;
        renderFilePreview();
    });
}

// ── Toast ─────────────────────────────────────────────────────────────────────
function showToast(message, isError = true) {
    if (!toast) { return; }
    toast.textContent = message;
    toast.style.background = isError ? '#dc2626' : '#16a34a';
    toast.classList.add('show');
    setTimeout(() => toast.classList.remove('show'), 3500);
}

// ── Хелперы ───────────────────────────────────────────────────────────────────
function escHtml(str) {
    return (str || '').replace(/&/g, '&amp;')
        .replace(/</g, '&lt;')
        .replace(/>/g, '&gt;')
        .replace(/"/g, '&quot;');
}

function formatTime(unixSec) {
    if (!unixSec) { return ''; }
    return new Date(unixSec * 1000).toLocaleTimeString('ru-RU', { hour: '2-digit', minute: '2-digit' });
}

function formatDateLabel(unixSec) {
    if (!unixSec) { return 'Сегодня'; }
    const d = new Date(unixSec * 1000);
    const today = new Date();
    const yesterday = new Date(today);
    yesterday.setDate(today.getDate() - 1);

    if (d.toDateString() === today.toDateString()) { return 'Сегодня'; }
    if (d.toDateString() === yesterday.toDateString()) { return 'Вчера'; }
    return d.toLocaleDateString('ru-RU', { day: 'numeric', month: 'long' });
}

// ── Рендер сообщения ─────────────────────────────────────────────────────────
function renderMessage(msg, isOwn = false, isSending = false) {
    if (!chatBody) { return null; }

    const emptyEl = document.getElementById('emptyState');
    if (emptyEl) { emptyEl.remove(); }

    const dateLabel = formatDateLabel(msg.sent_at);
    if (dateLabel !== lastRenderedDate) {
        const sep = document.createElement('div');
        sep.className = 'date-sep';
        sep.textContent = dateLabel;
        chatBody.appendChild(sep);
        lastRenderedDate = dateLabel;
    }

    const div = document.createElement('div');
    div.className = 'msg' + (isOwn ? ' own' : '');
    if (msg.message_id) { div.dataset.msgId = msg.message_id; }

    const senderName = msg.sender_name || (isOwn ? (Session.getUserName() || 'Я') : '?');
    const initials = senderName.trim().split(' ').slice(0, 2).map(w => w[0]).join('').toUpperCase();
    const fileHtml = msg.attached_file_path
        ? `<div class="attach-chip">📄 ${escHtml(msg.attached_file_path)}</div>` : '';

    div.innerHTML = `
        <div class="msg-avatar">${escHtml(initials)}</div>
        <div class="msg-content">
            <div class="msg-meta">
                <span class="msg-name">${escHtml(senderName)}</span>
                <span class="msg-time">${formatTime(msg.sent_at)}</span>
            </div>
            <div class="msg-bubble${isSending ? ' sending' : ''}">
                ${msg.text_content ? escHtml(msg.text_content) : ''}${fileHtml}
            </div>
        </div>`;

    chatBody.appendChild(div);
    chatBody.scrollTop = chatBody.scrollHeight;
    return div;
}

// ── Отправка сообщения ────────────────────────────────────────────────────────
async function sendMessage() {
    if (!msgText || !sendBtn) { return; }

    const userId = Session.getUserId();
    if (!userId || userId <= 0) {
        showToast('Необходимо авторизоваться');
        return;
    }

    const textContent = msgText.value.trim();
    const attachedFilePath = selectedFile ? selectedFile.name : '';

    if (!textContent && !attachedFilePath) {
        showToast('Введите сообщение или прикрепите файл');
        return;
    }

    sendBtn.disabled = true;

    const userName = Session.getUserName() || `Сотрудник #${userId}`;
    const payload = {
        requestType: 'sendMessage',
        sender_id: userId,
        sender_name: userName,
        chat_id: currentChatId,
        text_content: textContent,
        attached_file_path: attachedFilePath,
    };

    // Оптимистичный рендер
    const tempDiv = renderMessage(
        { sender_name: userName, text_content: textContent, attached_file_path: attachedFilePath, sent_at: null },
        true, true
    );

    msgText.value = '';
    msgText.style.height = 'auto';
    selectedFile = null;
    renderFilePreview();

    try {
        const response = await fetch(`${API_BASE}/messenger/send`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(payload),
        });

        const data = await response.json();

        if (!response.ok) {
            markFailed(tempDiv, data.error || `HTTP ${response.status}`);
        } else {
            if (tempDiv) {
                tempDiv.querySelector('.msg-bubble')?.classList.remove('sending');
            }
            if (data.message_id && data.message_id > lastMessageId) {
                lastMessageId = data.message_id;
                if (tempDiv) { tempDiv.dataset.msgId = data.message_id; }
            }
        }
    } catch {
        markFailed(tempDiv, 'Нет связи с сервером');
    } finally {
        sendBtn.disabled = false;
        msgText.focus();
    }
}

function markFailed(div, errorText) {
    if (!div) { return; }
    const bubble = div.querySelector('.msg-bubble');
    if (bubble) {
        bubble.classList.remove('sending');
        bubble.classList.add('failed');
        bubble.title = errorText;
    }
    showToast('Ошибка: ' + errorText);
}

// ── Поллинг истории ───────────────────────────────────────────────────────────
async function pollMessages() {
    const userId = Session.getUserId();

    try {
        const url = `${API_BASE}/messenger/history` +
            `?chat_id=${currentChatId}` +
            `&after_message_id=${lastMessageId}` +
            `&limit=50`;

        const response = await fetch(url);
        if (!response.ok) { return; }

        const data = await response.json();
        const messages = data.messages || [];

        for (const msg of messages) {
            if (msg.message_id <= lastMessageId) { continue; }

            // Проверяем, не отрисовано ли уже это сообщение (оптимистичный рендер)
            if (chatBody.querySelector(`[data-msg-id="${msg.message_id}"]`)) {
                if (msg.message_id > lastMessageId) { lastMessageId = msg.message_id; }
                continue;
            }

            const isOwn = userId !== null && msg.sender_id === userId;
            renderMessage(msg, isOwn);

            if (msg.message_id > lastMessageId) {
                lastMessageId = msg.message_id;
            }
        }

        // Обновляем превью последнего сообщения в списке чатов
        if (messages.length > 0) {
            const last = messages[messages.length - 1];
            const preview = document.getElementById('chatPreview' + currentChatId);
            if (preview && last.text_content) {
                preview.textContent = last.text_content.slice(0, 40);
            }
        }
    } catch {
        /* Молча — временные сбои соединения не критичны */
    }
}

function startPolling() {
    if (pollTimer) { clearInterval(pollTimer); }
    pollMessages();
    pollTimer = setInterval(pollMessages, POLL_INTERVAL);
}