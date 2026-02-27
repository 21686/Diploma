/**
 * cache/session.js
 *
 * Централизованный модуль локальных метаданных пользователя.
 * Хранит данные в localStorage с префиксом "pulse_".
 *
 * Метаданные:
 *   userId      — id сотрудника в базе данных
 *   userName    — ФИО сотрудника
 *   theme       — 'light' | 'dark'
 *   minimal     — boolean, минималистичный режим интерфейса
 *   authToken   — JWT-токен авторизации
 */

'use strict';

const Session = (() => {
    const KEYS = {
        userId: 'pulse_user_id',
        userName: 'pulse_user_name',
        theme: 'pulse_theme',
        minimal: 'pulse_minimal',
        authToken: 'pulse_auth_token',
    };

    // ── Чтение ─────────────────────────────────────────────────────────────

    function getUserId() {
        const v = localStorage.getItem(KEYS.userId);
        return v ? parseInt(v, 10) : null;
    }

    function getUserName() {
        return localStorage.getItem(KEYS.userName) || '';
    }

    function getTheme() {
        return localStorage.getItem(KEYS.theme) || 'light';
    }

    function isMinimal() {
        return localStorage.getItem(KEYS.minimal) === 'true';
    }

    function getAuthToken() {
        return localStorage.getItem(KEYS.authToken) || null;
    }

    // ── Запись ─────────────────────────────────────────────────────────────

    function setUserId(id) {
        if (id !== null && id !== undefined) {
            localStorage.setItem(KEYS.userId, String(id));
        } else {
            localStorage.removeItem(KEYS.userId);
        }
    }

    function setUserName(name) {
        localStorage.setItem(KEYS.userName, name || '');
    }

    function setTheme(theme) {
        localStorage.setItem(KEYS.theme, theme);
    }

    function setMinimal(flag) {
        localStorage.setItem(KEYS.minimal, flag ? 'true' : 'false');
    }

    function setAuthToken(token) {
        if (token) {
            localStorage.setItem(KEYS.authToken, token);
        } else {
            localStorage.removeItem(KEYS.authToken);
        }
    }

    // ── Очистка сессии (выход) ─────────────────────────────────────────────

    function clearSession() {
        localStorage.removeItem(KEYS.userId);
        localStorage.removeItem(KEYS.userName);
        localStorage.removeItem(KEYS.authToken);
        // Тема и минималистичный режим сохраняются между сессиями
    }

    // ── Применение темы к документу ───────────────────────────────────────

    function applyTheme() {
        const theme = getTheme();
        const minimal = isMinimal();

        document.documentElement.setAttribute('data-theme', theme);

        if (minimal) {
            document.documentElement.classList.add('minimal');
        } else {
            document.documentElement.classList.remove('minimal');
        }
    }

    // ── Публичный API ──────────────────────────────────────────────────────

    return {
        getUserId,
        getUserName,
        getTheme,
        isMinimal,
        getAuthToken,
        setUserId,
        setUserName,
        setTheme,
        setMinimal,
        setAuthToken,
        clearSession,
        applyTheme,
    };
})();

// Применяем тему немедленно — до DOMContentLoaded, чтобы не было мерцания.
// ВАЖНО: этот скрипт должен подключаться в <head> страницы, а не в конце <body>.
Session.applyTheme();