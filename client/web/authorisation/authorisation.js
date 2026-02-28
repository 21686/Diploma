'use strict';

// authorisation.js — обработка формы входа.
// Зависит от ../cache/session.js (подключён раньше в HTML).
// Ожидаемый ответ сервера: { token, user_id, full_name }

document.getElementById('authForm').addEventListener('submit', async (e) => {
    e.preventDefault();

    const resultEl = document.getElementById('result');
    const loginBtn = document.getElementById('loginBtn');
    const formData = new FormData(e.target);
    const email = formData.get('email')?.toString().trim();
    const password = formData.get('password')?.toString();

    resultEl.className = '';
    resultEl.textContent = '';

    // ── Клиентская валидация ─────────────────────────────────────────────
    if (!email || !password) {
        resultEl.textContent = 'Пожалуйста, заполните все поля';
        return;
    }

    const emailRegex = /^[^\s@]+@[^\s@]+\.[^\s@]+$/;
    if (!emailRegex.test(email)) {
        resultEl.textContent = 'Некорректный формат email';
        return;
    }

    // ── Запрос к серверу ─────────────────────────────────────────────────
    loginBtn.disabled = true;
    loginBtn.textContent = 'Вход...';

    try {
        const response = await fetch('http://localhost:50501/api/v1/auth/login', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                requestType: 'authRequest',
                email,
                password,
            }),
        });

        // Читаем тело как текст сначала — защита от пустого тела
        const rawText = await response.text();
        console.log('[Auth] HTTP status:', response.status);
        console.log('[Auth] Raw response body:', rawText);

        if (!rawText || rawText.trim() === '') {
            resultEl.textContent = 'Сервер вернул пустой ответ. Пересоберите проект.';
            return;
        }

        let result;
        try {
            result = JSON.parse(rawText);
        } catch {
            resultEl.textContent = 'Некорректный ответ сервера: ' + rawText.slice(0, 80);
            return;
        }

        console.log('[Auth] Parsed result:', result);

        if (response.ok && result.token) {
            // Сохраняем данные сессии
            Session.setAuthToken(result.token);
            Session.setUserId(result.user_id ?? null);
            Session.setUserName(result.full_name ?? '');

            console.log('[Auth] Session saved. userId=', Session.getUserId(),
                        'userName=', Session.getUserName());

            resultEl.className = 'success';
            resultEl.textContent = 'Успешный вход! Перенаправление...';

            setTimeout(() => {
                window.location.href = '../main_page/main.html';
            }, 400);
        } else {
            resultEl.textContent = result.error || 'Ошибка аутентификации';
        }
    } catch (err) {
        console.error('[Auth] Exception:', err);
        if (err.name === 'TypeError' && err.message.includes('fetch')) {
            resultEl.textContent = 'Не удалось подключиться к серверу (порт 50501)';
        } else {
            resultEl.textContent = 'Ошибка: ' + err.message;
        }
    } finally {
        loginBtn.disabled = false;
        loginBtn.textContent = 'Войти';
    }
});