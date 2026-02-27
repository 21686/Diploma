'use strict';

// profile.js — загружает данные профиля и управляет настройками интерфейса.
// Зависит от ../cache/session.js (подключён раньше в HTML).

document.addEventListener('DOMContentLoaded', async () => {

    // ── DOM refs ──────────────────────────────────────────────────────────
    const avatarEl = document.getElementById('avatarEl');
    const fullNameEl = document.getElementById('fullNameEl');
    const emailEl = document.getElementById('emailEl');
    const positionEl = document.getElementById('positionEl');
    const foldersListEl = document.getElementById('foldersList');

    const themeLightEl = document.getElementById('themeLight');
    const themeDarkEl = document.getElementById('themeDark');
    const minimalToggle = document.getElementById('minimalToggle');

    // ── Восстанавливаем текущие настройки из session.js ──────────────────
    if (Session.getTheme() === 'dark') {
        themeDarkEl.checked = true;
    } else {
        themeLightEl.checked = true;
    }

    minimalToggle.checked = Session.isMinimal();

    // ── Переключение темы ─────────────────────────────────────────────────
    document.querySelectorAll('input[name="theme"]').forEach(radio => {
        radio.addEventListener('change', () => {
            Session.setTheme(radio.value);
            Session.applyTheme();
        });
    });

    // ── Переключение минималистичного режима ──────────────────────────────
    minimalToggle.addEventListener('change', () => {
        Session.setMinimal(minimalToggle.checked);
        Session.applyTheme();
    });

    // ── Загрузка данных профиля ───────────────────────────────────────────
    const userId = Session.getUserId();
    if (!userId) {
        window.location.href = '../authorisation/authorisation.html';
        return;
    }

    try {
        const response = await fetch(
            `http://localhost:50501/api/v1/profile?user_id=${userId}`,
            { method: 'GET', headers: { 'Accept': 'application/json' } }
        );

        if (!response.ok) {
            throw new Error(`HTTP ${response.status}`);
        }

        const data = await response.json();

        if (avatarEl) { avatarEl.textContent = data.avatar || '👤'; }
        if (fullNameEl) { fullNameEl.textContent = data.full_name || 'Не указано'; }
        if (emailEl) { emailEl.textContent = data.email || '—'; }
        if (positionEl) { positionEl.textContent = data.position || '—'; }

        // Сохраняем имя в кеш
        if (data.full_name) { Session.setUserName(data.full_name); }

        // Список папок
        if (Array.isArray(data.folders_list) && data.folders_list.length > 0) {
            foldersListEl.innerHTML = data.folders_list.map(folder => `
                <li>
                    <div class="folder-icon">📁</div>
                    <span>${escHtml(folder)}</span>
                </li>`).join('');
        } else {
            foldersListEl.innerHTML = '<li>Нет доступных папок</li>';
        }

    } catch (err) {
        console.error('Ошибка загрузки профиля:', err);
        if (fullNameEl) { fullNameEl.textContent = 'Ошибка загрузки'; }
        if (foldersListEl) { foldersListEl.innerHTML = '<li>Не удалось загрузить данные</li>'; }
    }
});

function escHtml(str) {
    return (str || '')
        .replace(/&/g, '&amp;')
        .replace(/</g, '&lt;')
        .replace(/>/g, '&gt;');
}