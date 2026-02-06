// profile.js

document.addEventListener('DOMContentLoaded', async function () {
    const avatarEl = document.querySelector('.avatar');
    const fullNameEl = document.querySelector('.full-name');
    const emailEl = document.querySelector('.email');
    const positionEl = document.querySelector('.position');
    const foldersListEl = document.querySelector('.folders-list');

    fullNameEl.textContent = 'Загрузка...';
    emailEl.textContent = '—';
    positionEl.textContent = '—';
    foldersListEl.innerHTML = '<li class="loading">Загрузка списка папок...</li>';

    try {
        const response = await fetch('http://localhost:50501/api/v1/profile', {
            method: 'GET',
            headers: {
                'Accept': 'application/json'
            }
        });

        if (!response.ok) {
            throw new Error(`HTTP ${response.status}`);
        }

        const data = await response.json();

        avatarEl.textContent = data.avatar || '👤';
        fullNameEl.textContent = data.full_name || 'Не указано';
        emailEl.textContent = data.email || '—';
        positionEl.textContent = data.position || '—';

        if (Array.isArray(data.folders_list) && data.folders_list.length > 0) {
            foldersListEl.innerHTML = data.folders_list.map(folder => `<li>${folder}</li>`).join('');
        } else {
            foldersListEl.innerHTML = '<li>Нет доступных папок</li>';
        }

    } catch (error) {
        console.error('Ошибка загрузки профиля:', error);
        fullNameEl.textContent = 'Ошибка загрузки';
        foldersListEl.innerHTML = '<li>Не удалось загрузить данные</li>';
    }
});