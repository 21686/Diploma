// messanger.js
'use strict';

const API_BASE       = 'http://localhost:50501/api/v1';
const POLL_INTERVAL  = 3000;
const CHAT_ID        = 1;   // General chat — chat_id FK on Chats table

// ── State ──────────────────────────────────────────────────────────────────────
let selectedFile      = null;   // одиночный файл (attached_file_path VARCHAR 1024)
let lastMessageId     = 0;      // для polling: after_message_id
let currentSenderId   = null;   // employee_id из Employees (int)
let currentSenderName = '';     // full_name из Employees (для отображения)

// ── DOM refs ───────────────────────────────────────────────────────────────────
const chatBody     = document.getElementById('chatBody');
const emptyState   = document.getElementById('emptyState');
const senderId     = document.getElementById('senderId');
const msgText      = document.getElementById('msgText');
const sendBtn      = document.getElementById('sendBtn');
const attachBtn    = document.getElementById('attachBtn');
const fileInput    = document.getElementById('fileInput');
const filePreview  = document.getElementById('filePreview');
const toast        = document.getElementById('toast');
const senderInfo   = document.getElementById('senderInfo');

// ── Toast ──────────────────────────────────────────────────────────────────────
function showToast(message, isError = true) {
    toast.textContent = message;
    toast.style.background = isError ? '#e74c3c' : '#2ecc71';
    toast.classList.add('show');
    setTimeout(() => toast.classList.remove('show'), 3500);
}

// ── Auto-grow textarea ─────────────────────────────────────────────────────────
msgText.addEventListener('input', () => {
    msgText.style.height = 'auto';
    msgText.style.height = Math.min(msgText.scrollHeight, 140) + 'px';
});

// ── File attach (один файл, путь ≤ 1024 символов) ─────────────────────────────
attachBtn.addEventListener('click', () => fileInput.click());

fileInput.addEventListener('change', () => {
    const file = fileInput.files[0];
    if (!file) return;

    if (file.name.length > 1024) {
        showToast('Имя файла слишком длинное (макс. 1024 символа)');
        fileInput.value = '';
        return;
    }

    selectedFile = file;
    fileInput.value = '';
    renderFilePreview();
});

function renderFilePreview() {
    if (!selectedFile) {
        filePreview.innerHTML = '';
        return;
    }
    filePreview.innerHTML = `
        <div class="file-tag">
            📄 ${escHtml(selectedFile.name)}
            <button id="removeFile" title="Убрать">×</button>
        </div>
    `;
    document.getElementById('removeFile').addEventListener('click', () => {
        selectedFile = null;
        renderFilePreview();
    });
}

// ── Send on Enter (Shift+Enter = newline) ──────────────────────────────────────
msgText.addEventListener('keydown', (e) => {
    if (e.key === 'Enter' && !e.shiftKey) {
        e.preventDefault();
        sendMessage();
    }
});
sendBtn.addEventListener('click', sendMessage);

// ── Resolve sender: lookup employee by ID ─────────────────────────────────────
// sender_id — FK на Employees(employee_id).
// В реальном приложении берётся из JWT; здесь вводится вручную.
senderId.addEventListener('change', async () => {
    const value = parseInt(senderId.value.trim(), 10);
    if (!value || value <= 0) {
        currentSenderId   = null;
        currentSenderName = '';
        senderInfo.textContent = '';
        return;
    }

    // Запрашиваем имя сотрудника с сервера
    try {
        const response = await fetch(`${API_BASE}/employee/${value}`);
        if (response.ok) {
            const data = await response.json();
            currentSenderId   = value;
            currentSenderName = data.full_name || `Сотрудник #${value}`;
            senderInfo.textContent = `✓ ${currentSenderName}`;
            senderInfo.style.color = '#3ecf8e';
        } else {
            currentSenderId   = null;
            currentSenderName = '';
            senderInfo.textContent = '✗ Сотрудник не найден';
            senderInfo.style.color = '#e74c3c';
        }
    } catch {
        // Сервер недоступен — используем ID как есть, имя подтянется из БД при отправке
        currentSenderId   = value;
        currentSenderName = `Сотрудник #${value}`;
        senderInfo.textContent = `ID ${value}`;
        senderInfo.style.color = '#6b7394';
    }

    localStorage.setItem('pulse_sender_id', value.toString());
});

// ── Helper: HTML escape ────────────────────────────────────────────────────────
function escHtml(str) {
    return (str || '')
        .replace(/&/g, '&amp;')
        .replace(/</g, '&lt;')
        .replace(/>/g, '&gt;')
        .replace(/"/g, '&quot;');
}

// ── Format timestamp ───────────────────────────────────────────────────────────
function formatTime(unixSec) {
    if (!unixSec) return '';
    const d = new Date(unixSec * 1000);
    return d.toLocaleTimeString('ru-RU', { hour: '2-digit', minute: '2-digit' });
}

function formatDateLabel(unixSec) {
    if (!unixSec) return 'Сегодня';
    const d     = new Date(unixSec * 1000);
    const today = new Date();
    if (d.toDateString() === today.toDateString()) return 'Сегодня';
    const yesterday = new Date(today);
    yesterday.setDate(today.getDate() - 1);
    if (d.toDateString() === yesterday.toDateString()) return 'Вчера';
    return d.toLocaleDateString('ru-RU', { day: 'numeric', month: 'long' });
}

// ── Render one message ─────────────────────────────────────────────────────────
let lastRenderedDate = null;

function renderMessage(msg, isOwn = false, isSending = false) {
    if (emptyState) emptyState.style.display = 'none';

    // Date separator
    const dateLabel = formatDateLabel(msg.sent_at);
    if (dateLabel !== lastRenderedDate) {
        const sep = document.createElement('div');
        sep.className   = 'date-sep';
        sep.textContent = dateLabel;
        chatBody.appendChild(sep);
        lastRenderedDate = dateLabel;
    }

    const div = document.createElement('div');
    div.className = 'msg' + (isOwn ? ' own' : '');
    if (msg.message_id) div.dataset.msgId = msg.message_id;

    // Инициалы для аватара
    const initials = (msg.sender_name || '?')
        .trim().split(' ').slice(0, 2).map(w => w[0]).join('').toUpperCase();

    // Прикреплённый файл (одиночный, attached_file_path)
    const fileHtml = msg.attached_file_path
        ? `<div class="attachments"><div class="attach-chip">📄 ${escHtml(msg.attached_file_path)}</div></div>`
        : '';

    div.innerHTML = `
        <div class="msg-avatar">${escHtml(initials)}</div>
        <div class="msg-content">
            <div class="msg-meta">
                <span class="msg-name">${escHtml(msg.sender_name)}</span>
                ${msg.department ? `<span class="msg-dept">${escHtml(msg.department)}</span>` : ''}
                <span class="msg-time">${formatTime(msg.sent_at)}</span>
            </div>
            <div class="msg-bubble${isSending ? ' sending' : ''}">
                ${msg.text_content ? escHtml(msg.text_content) : ''}
                ${fileHtml}
            </div>
        </div>
    `;

    chatBody.appendChild(div);
    chatBody.scrollTop = chatBody.scrollHeight;
    return div;
}

// ── sendMessage ────────────────────────────────────────────────────────────────
async function sendMessage() {
    if (!currentSenderId || currentSenderId <= 0) {
        showToast('Введите ваш ID сотрудника');
        senderId.focus();
        return;
    }

    const textContent       = msgText.value.trim();
    const attachedFilePath  = selectedFile ? selectedFile.name : '';

    if (!textContent && !attachedFilePath) {
        showToast('Введите сообщение или прикрепите файл');
        return;
    }

    sendBtn.disabled = true;

    const payload = {
        requestType:         'sendMessage',
        sender_id:           currentSenderId,      // INT FK → Employees(employee_id)
        chat_id:             CHAT_ID,              // INT FK → Chats(chat_id)
        text_content:        textContent,          // TEXT
        attached_file_path:  attachedFilePath,     // VARCHAR(1024)
    };

    // Оптимистичный рендер
    const tempDiv = renderMessage({
        sender_name:        currentSenderName,
        department:         '',
        text_content:       textContent,
        attached_file_path: attachedFilePath,
        sent_at:            null,
    }, true, true);

    // Очищаем поля ввода
    msgText.value = '';
    msgText.style.height = 'auto';
    selectedFile = null;
    renderFilePreview();

    try {
        const response = await fetch(`${API_BASE}/messenger/send`, {
            method:  'POST',
            headers: { 'Content-Type': 'application/json' },
            body:    JSON.stringify(payload),
        });

        const data = await response.json();

        if (!response.ok) {
            markFailed(tempDiv, data.error || `HTTP ${response.status}`);
        } else {
            tempDiv.querySelector('.msg-bubble').classList.remove('sending');
            if (data.message_id && data.message_id > lastMessageId) {
                lastMessageId = data.message_id;
                tempDiv.dataset.msgId = data.message_id;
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
    const bubble = div.querySelector('.msg-bubble');
    if (bubble) {
        bubble.classList.remove('sending');
        bubble.style.borderColor = '#e74c3c';
        bubble.title = errorText;
    }
    showToast('Ошибка: ' + errorText);
}

// ── Polling ────────────────────────────────────────────────────────────────────
async function pollMessages() {
    try {
        const url = `${API_BASE}/messenger/history`
            + `?chat_id=${CHAT_ID}`
            + `&after_message_id=${lastMessageId}`
            + `&limit=50`;

        const response = await fetch(url);
        if (!response.ok) return;

        const data = await response.json();
        const messages = data.messages || [];

        for (const msg of messages) {
            if (msg.message_id <= lastMessageId) continue;

            // Не дублируем собственные оптимистичные сообщения
            const alreadyRendered = chatBody.querySelector(`[data-msg-id="${msg.message_id}"]`);
            if (alreadyRendered) {
                if (msg.message_id > lastMessageId) lastMessageId = msg.message_id;
                continue;
            }

            const isOwn = currentSenderId && msg.sender_id === currentSenderId;
            renderMessage(msg, isOwn);
            if (msg.message_id > lastMessageId) lastMessageId = msg.message_id;
        }
    } catch {
        // silent
    }
}

// ── Init ───────────────────────────────────────────────────────────────────────
async function init() {
    // Восстанавливаем sender_id из localStorage
    const savedId = localStorage.getItem('pulse_sender_id');
    if (savedId) {
        senderId.value = savedId;
        senderId.dispatchEvent(new Event('change'));
    }

    await pollMessages();
    setInterval(pollMessages, POLL_INTERVAL);
}

document.addEventListener('DOMContentLoaded', init);
