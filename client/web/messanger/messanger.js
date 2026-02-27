'use strict';

// ── Config ─────────────────────────────────────────────────────────────────────
const API_BASE = 'http://localhost:50501/api/v1';
const POLL_INTERVAL = 3000;

// ── State ──────────────────────────────────────────────────────────────────────
let currentChatId = 1;
let selectedFile = null;
let lastMessageId = 0;
let currentSenderId = null;
let currentSenderName = '';

// ── DOM refs ───────────────────────────────────────────────────────────────────
const chatBody = document.getElementById('chatBody');
const senderId = document.getElementById('senderId');
const msgText = document.getElementById('msgText');
const sendBtn = document.getElementById('sendBtn');
const attachBtn = document.getElementById('attachBtn');
const fileInput = document.getElementById('fileInput');
const filePreview = document.getElementById('filePreview');
const toast = document.getElementById('toast');
const senderInfo = document.getElementById('senderInfo');
const chatTitle = document.getElementById('chatTitle');

// ── Toast ──────────────────────────────────────────────────────────────────────
function showToast(message, isError = true) {
    toast.textContent = message;
    toast.style.background = isError ? '#e74c3c' : '#27ae60';
    toast.classList.add('show');
    setTimeout(() => toast.classList.remove('show'), 3500);
}

// ── Chat selection ─────────────────────────────────────────────────────────────
function selectChat(chatId, name) {
    if (chatId === currentChatId) { return; }
    document.querySelectorAll('.chat-item').forEach(el => el.classList.remove('active'));
    const item = document.getElementById('chatItem' + chatId);
    if (item) { item.classList.add('active'); }
    currentChatId = chatId;
    lastMessageId = 0;
    chatTitle.textContent = name;
    chatBody.innerHTML = '<div class="empty-state" id="emptyState"><div style="font-size:40px">💬</div><p>Нет сообщений. Начните диалог!</p></div>';
    lastRenderedDate = null;
    pollMessages();
}

// ── Auto-grow textarea ─────────────────────────────────────────────────────────
msgText.addEventListener('input', () => {
    msgText.style.height = 'auto';
    msgText.style.height = Math.min(msgText.scrollHeight, 140) + 'px';
});

// ── File attach ────────────────────────────────────────────────────────────────
attachBtn.addEventListener('click', () => fileInput.click());
fileInput.addEventListener('change', () => {
    const file = fileInput.files[0];
    if (!file) { return; }
    if (file.name.length > 1024) { showToast('Имя файла слишком длинное'); fileInput.value = ''; return; }
    selectedFile = file;
    fileInput.value = '';
    renderFilePreview();
});

function renderFilePreview() {
    if (!selectedFile) { filePreview.innerHTML = ''; return; }
    filePreview.innerHTML = `<div class="file-tag">📄 ${escHtml(selectedFile.name)}<button id="removeFile">×</button></div>`;
    document.getElementById('removeFile').addEventListener('click', () => { selectedFile = null; renderFilePreview(); });
}

// ── Send on Enter ──────────────────────────────────────────────────────────────
msgText.addEventListener('keydown', (e) => {
    if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); sendMessage(); }
});
sendBtn.addEventListener('click', sendMessage);

// ── Resolve sender ─────────────────────────────────────────────────────────────
senderId.addEventListener('change', async () => {
    const value = parseInt(senderId.value.trim(), 10);
    if (!value || value <= 0) { currentSenderId = null; currentSenderName = ''; senderInfo.textContent = ''; return; }
    try {
        const response = await fetch(`${API_BASE}/employee/${value}`);
        if (response.ok) {
            const data = await response.json();
            currentSenderId = value; currentSenderName = data.full_name || `Сотрудник #${value}`;
            senderInfo.textContent = `✓ ${currentSenderName}`; senderInfo.style.color = '#27ae60';
        } else {
            currentSenderId = null; currentSenderName = '';
            senderInfo.textContent = '✗ Сотрудник не найден'; senderInfo.style.color = '#e74c3c';
        }
    } catch {
        currentSenderId = value; currentSenderName = `Сотрудник #${value}`;
        senderInfo.textContent = `ID ${value}`; senderInfo.style.color = '#7f8c8d';
    }
    localStorage.setItem('pulse_sender_id', value.toString());
});

// ── Helpers ────────────────────────────────────────────────────────────────────
function escHtml(str) {
    return (str || '').replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
}
function formatTime(unixSec) {
    if (!unixSec) { return ''; }
    return new Date(unixSec * 1000).toLocaleTimeString('ru-RU', { hour: '2-digit', minute: '2-digit' });
}
function formatDateLabel(unixSec) {
    if (!unixSec) { return 'Сегодня'; }
    const d = new Date(unixSec * 1000), today = new Date();
    if (d.toDateString() === today.toDateString()) { return 'Сегодня'; }
    const yesterday = new Date(today); yesterday.setDate(today.getDate() - 1);
    if (d.toDateString() === yesterday.toDateString()) { return 'Вчера'; }
    return d.toLocaleDateString('ru-RU', { day: 'numeric', month: 'long' });
}

// ── Render message ─────────────────────────────────────────────────────────────
let lastRenderedDate = null;

function renderMessage(msg, isOwn = false, isSending = false) {
    const empty = document.getElementById('emptyState');
    if (empty) { empty.style.display = 'none'; }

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

    const initials = (msg.sender_name || '?').trim().split(' ').slice(0, 2).map(w => w[0]).join('').toUpperCase();
    const fileHtml = msg.attached_file_path
        ? `<div class="attach-chip">📄 ${escHtml(msg.attached_file_path)}</div>` : '';

    div.innerHTML = `
        <div class="msg-avatar">${escHtml(initials)}</div>
        <div class="msg-content">
            <div class="msg-meta">
                <span class="msg-name">${escHtml(msg.sender_name || '')}</span>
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

// ── Send ───────────────────────────────────────────────────────────────────────
async function sendMessage() {
    if (!currentSenderId || currentSenderId <= 0) { showToast('Введите ваш ID сотрудника'); senderId.focus(); return; }
    const textContent = msgText.value.trim();
    const attachedFilePath = selectedFile ? selectedFile.name : '';
    if (!textContent && !attachedFilePath) { showToast('Введите сообщение или прикрепите файл'); return; }

    sendBtn.disabled = true;
    const payload = { requestType: 'sendMessage', sender_id: currentSenderId, chat_id: currentChatId, text_content: textContent, attached_file_path: attachedFilePath };
    const tempDiv = renderMessage({ sender_name: currentSenderName, text_content: textContent, attached_file_path: attachedFilePath, sent_at: null }, true, true);

    msgText.value = ''; msgText.style.height = 'auto'; selectedFile = null; renderFilePreview();

    try {
        const response = await fetch(`${API_BASE}/messenger/send`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(payload) });
        const data = await response.json();
        if (!response.ok) {
            markFailed(tempDiv, data.error || `HTTP ${response.status}`);
        } else {
            tempDiv.querySelector('.msg-bubble').classList.remove('sending');
            if (data.message_id && data.message_id > lastMessageId) { lastMessageId = data.message_id; tempDiv.dataset.msgId = data.message_id; }
        }
    } catch { markFailed(tempDiv, 'Нет связи с сервером'); }
    finally { sendBtn.disabled = false; msgText.focus(); }
}

function markFailed(div, errorText) {
    const bubble = div.querySelector('.msg-bubble');
    if (bubble) { bubble.classList.remove('sending'); bubble.classList.add('failed'); bubble.title = errorText; }
    showToast('Ошибка: ' + errorText);
}

// ── Polling ────────────────────────────────────────────────────────────────────
async function pollMessages() {
    try {
        const response = await fetch(`${API_BASE}/messenger/history?chat_id=${currentChatId}&after_message_id=${lastMessageId}&limit=50`);
        if (!response.ok) { return; }
        const data = await response.json();
        for (const msg of (data.messages || [])) {
            if (msg.message_id <= lastMessageId) { continue; }
            if (chatBody.querySelector(`[data-msg-id="${msg.message_id}"]`)) { if (msg.message_id > lastMessageId) { lastMessageId = msg.message_id; } continue; }
            renderMessage(msg, currentSenderId && msg.sender_id === currentSenderId);
            if (msg.message_id > lastMessageId) { lastMessageId = msg.message_id; }
        }
        if ((data.messages || []).length > 0) {
            const last = data.messages[data.messages.length - 1];
            const preview = document.getElementById('chatPreview' + currentChatId);
            if (preview && last.text_content) { preview.textContent = last.text_content.slice(0, 40); }
        }
    } catch { /* silent */ }
}

// ── Init ───────────────────────────────────────────────────────────────────────
async function init() {
    const savedId = localStorage.getItem('pulse_sender_id');
    if (savedId) { senderId.value = savedId; senderId.dispatchEvent(new Event('change')); }
    await pollMessages();
    setInterval(pollMessages, POLL_INTERVAL);
}

document.addEventListener('DOMContentLoaded', init);