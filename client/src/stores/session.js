import { defineStore } from 'pinia'
import { ref, computed } from 'vue'

/**
 * session.js (Pinia store)
 *
 * Централизованный модуль метаданных пользователя.
 * Хранит данные в localStorage с префиксом "pulse_".
 * Полностью заменяет оригинальный cache/session.js.
 */

const KEYS = {
    userId: 'pulse_user_id',
    userName: 'pulse_user_name',
    userEmail: 'pulse_user_email',
    theme: 'pulse_theme',
    minimal: 'pulse_minimal',
    authToken: 'pulse_auth_token',
}

export const useSessionStore = defineStore('session', () => {
    // ── Реактивное состояние ────────────────────────────────────────────────────

    const userId = ref(getUserIdFromStorage())
    const userName = ref(localStorage.getItem(KEYS.userName) || '')
    const theme = ref(localStorage.getItem(KEYS.theme) || 'light')
    const minimal = ref(localStorage.getItem(KEYS.minimal) === 'true')
    const authToken = ref(localStorage.getItem(KEYS.authToken) || null)
    const userEmail = ref(localStorage.getItem(KEYS.userEmail) || '')

    const isAuthenticated = computed(() => !!authToken.value && !!userId.value)

    // ── Чтение ─────────────────────────────────────────────────────────────────

    function getUserIdFromStorage() {
        const v = localStorage.getItem(KEYS.userId)
        return v ? parseInt(v, 10) : null
    }

    // ── Запись ─────────────────────────────────────────────────────────────────

    function setUserId(id) {
        userId.value = id
        if (id !== null && id !== undefined) {
            localStorage.setItem(KEYS.userId, String(id))
        } else {
            localStorage.removeItem(KEYS.userId)
        }
    }

    function setUserName(name) {
        userName.value = name || ''
        localStorage.setItem(KEYS.userName, name || '')
    }

    function setTheme(newTheme) {
        theme.value = newTheme
        localStorage.setItem(KEYS.theme, newTheme)
        applyTheme()
    }

    function setMinimal(flag) {
        minimal.value = flag
        localStorage.setItem(KEYS.minimal, flag ? 'true' : 'false')
        applyTheme()
    }

    function setAuthToken(token) {
        authToken.value = token
        if (token) {
            localStorage.setItem(KEYS.authToken, token)
        } else {
            localStorage.removeItem(KEYS.authToken)
        }
    }
    function setUserEmail(email) {
        userEmail.value = email || ''
        localStorage.setItem(KEYS.userEmail, email || '')
    }
    // ── Применение темы ────────────────────────────────────────────────────────

    function applyTheme() {
        document.documentElement.setAttribute('data-theme', theme.value)
        if (minimal.value) {
            document.documentElement.classList.add('minimal')
        } else {
            document.documentElement.classList.remove('minimal')
        }
    }

    // ── Сброс сессии (выход) ───────────────────────────────────────────────────

    function clearSession() {
        userId.value = null
        userName.value = ''
        authToken.value = null
        localStorage.removeItem(KEYS.userId)
        localStorage.removeItem(KEYS.userName)
        localStorage.removeItem(KEYS.authToken)
        userEmail.value = ''
        localStorage.removeItem(KEYS.userEmail)
        // Тема и minimal сохраняются между сессиями
    }

    return {
        userId,
        userName,
        userEmail,
        theme,
        minimal,
        authToken,
        isAuthenticated,
        setUserId,
        setUserName,
        setUserEmail,
        setTheme,
        setMinimal,
        setAuthToken,
        clearSession,
        applyTheme,
    }
})