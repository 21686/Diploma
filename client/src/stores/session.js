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
    avatarPath: 'pulse_user_avatar',
    theme: 'pulse_theme',
    minimal: 'pulse_minimal',
    authToken: 'pulse_auth_token',
    palette: 'pulse_palette',
}

// CSS-переменные, контролируемые палитрой (применяются inline на :root)
const PALETTE_VARS = [
    '--accent', '--accent-hover', '--accent-glow', '--accent-fg',
    '--sidebar-act', '--sidebar-bg', '--bubble-out', '--bubble-in', '--shadow',
    '--bg', '--surface', '--surface-alt', '--border', '--chat-bg',
]

export const PALETTES = {
    violet: {
        label: 'Фиолетовый',
        swatch: '#7c3aed',
        light: {
            '--accent':       '#7c3aed',
            '--accent-hover': '#6d28d9',
            '--accent-glow':  'rgba(124, 58, 237, 0.12)',
            '--accent-fg':    '#ffffff',
            '--sidebar-act':  '#7c3aed',
            '--sidebar-bg':   '#100d1c',
            '--bubble-out':   '#7c3aed',
            '--bubble-in':    '#ffffff',
            '--shadow':       '0 4px 12px rgba(124, 58, 237, 0.08)',
            '--bg':           '#f7f6fb',
            '--surface':      '#ffffff',
            '--surface-alt':  '#f0edf8',
            '--border':       '#d8d4e8',
            '--chat-bg':      '#f4f2fa',
        },
        dark: {
            '--accent':       '#a78bfa',
            '--accent-hover': '#8b5cf6',
            '--accent-glow':  'rgba(167, 139, 250, 0.16)',
            '--bubble-in':    '#1d1929',
            '--bg':           '#0c0a14',
            '--surface':      '#13101f',
            '--surface-alt':  '#1d1929',
            '--border':       '#2c2838',
            '--chat-bg':      '#0a0814',
        },
    },
    emerald: {
        label: 'Изумрудный',
        swatch: '#059669',
        light: {
            '--accent':       '#059669',
            '--accent-hover': '#047857',
            '--accent-glow':  'rgba(5, 150, 105, 0.12)',
            '--accent-fg':    '#ffffff',
            '--sidebar-act':  '#059669',
            '--sidebar-bg':   '#061410',
            '--bubble-out':   '#059669',
            '--bubble-in':    '#ffffff',
            '--shadow':       '0 4px 12px rgba(5, 150, 105, 0.08)',
            '--bg':           '#f3fbf7',
            '--surface':      '#ffffff',
            '--surface-alt':  '#e8f7ef',
            '--border':       '#c6e8d7',
            '--chat-bg':      '#eef8f3',
        },
        dark: {
            '--accent':       '#34d399',
            '--accent-hover': '#10b981',
            '--accent-glow':  'rgba(52, 211, 153, 0.16)',
            '--bubble-in':    '#0f2219',
            '--bg':           '#07100d',
            '--surface':      '#0d1a14',
            '--surface-alt':  '#13231a',
            '--border':       '#1c3328',
            '--chat-bg':      '#060f0b',
        },
    },
    rose: {
        label: 'Розовый',
        swatch: '#e11d48',
        light: {
            '--accent':       '#e11d48',
            '--accent-hover': '#be123c',
            '--accent-glow':  'rgba(225, 29, 72, 0.12)',
            '--accent-fg':    '#ffffff',
            '--sidebar-act':  '#e11d48',
            '--sidebar-bg':   '#190810',
            '--bubble-out':   '#e11d48',
            '--bubble-in':    '#ffffff',
            '--shadow':       '0 4px 12px rgba(225, 29, 72, 0.08)',
            '--bg':           '#fdf5f7',
            '--surface':      '#ffffff',
            '--surface-alt':  '#faedf1',
            '--border':       '#e8ccd5',
            '--chat-bg':      '#faf0f3',
        },
        dark: {
            '--accent':       '#fb7185',
            '--accent-hover': '#f43f5e',
            '--accent-glow':  'rgba(251, 113, 133, 0.16)',
            '--bubble-in':    '#2a1019',
            '--bg':           '#130809',
            '--surface':      '#200e13',
            '--surface-alt':  '#2b141b',
            '--border':       '#3d1e27',
            '--chat-bg':      '#0f0608',
        },
    },
    slate: {
        label: 'Серый',
        swatch: '#475569',
        light: {
            '--accent':       '#475569',
            '--accent-hover': '#334155',
            '--accent-glow':  'rgba(71, 85, 105, 0.12)',
            '--accent-fg':    '#ffffff',
            '--sidebar-act':  '#475569',
            '--sidebar-bg':   '#0d0f12',
            '--bubble-out':   '#475569',
            '--bubble-in':    '#ffffff',
            '--shadow':       '0 4px 12px rgba(71, 85, 105, 0.08)',
            '--bg':           '#f5f6f8',
            '--surface':      '#ffffff',
            '--surface-alt':  '#eceef2',
            '--border':       '#d1d5de',
            '--chat-bg':      '#eef0f4',
        },
        dark: {
            '--accent':       '#94a3b8',
            '--accent-hover': '#64748b',
            '--accent-glow':  'rgba(148, 163, 184, 0.16)',
            '--bubble-in':    '#1a1e26',
            '--bg':           '#0a0c10',
            '--surface':      '#111318',
            '--surface-alt':  '#191c22',
            '--border':       '#262a33',
            '--chat-bg':      '#080a0e',
        },
    },
    amber: {
        label: 'Янтарный',
        swatch: '#d97706',
        light: {
            '--accent':       '#d97706',
            '--accent-hover': '#b45309',
            '--accent-glow':  'rgba(217, 119, 6, 0.12)',
            '--accent-fg':    '#ffffff',
            '--sidebar-act':  '#d97706',
            '--sidebar-bg':   '#140e04',
            '--bubble-out':   '#d97706',
            '--bubble-in':    '#ffffff',
            '--shadow':       '0 4px 12px rgba(217, 119, 6, 0.08)',
            '--bg':           '#fbf8f2',
            '--surface':      '#ffffff',
            '--surface-alt':  '#f5efe2',
            '--border':       '#e2d4b8',
            '--chat-bg':      '#f8f3ea',
        },
        dark: {
            '--accent':       '#fbbf24',
            '--accent-hover': '#f59e0b',
            '--accent-glow':  'rgba(251, 191, 36, 0.16)',
            '--bubble-in':    '#251d0c',
            '--bg':           '#100d06',
            '--surface':      '#1a1509',
            '--surface-alt':  '#231c0e',
            '--border':       '#332918',
            '--chat-bg':      '#0d0a04',
        },
    },
}

export const useSessionStore = defineStore('session', () => {
    // ── Реактивное состояние ────────────────────────────────────────────────────

    const userId = ref(getUserIdFromStorage())
    const userName = ref(localStorage.getItem(KEYS.userName) || '')
    const avatarPath = ref(localStorage.getItem(KEYS.avatarPath) || '')
    const theme = ref(localStorage.getItem(KEYS.theme) || 'light')
    const minimal = ref(localStorage.getItem(KEYS.minimal) === 'true')
    const authToken = ref(localStorage.getItem(KEYS.authToken) || null)
    const userEmail = ref(localStorage.getItem(KEYS.userEmail) || '')
    const palette = ref(localStorage.getItem(KEYS.palette) || 'violet')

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

    function setAvatarPath(path) {
        avatarPath.value = path || ''
        if (path) {
            localStorage.setItem(KEYS.avatarPath, path)
        } else {
            localStorage.removeItem(KEYS.avatarPath)
        }
    }
    // ── Палитра ────────────────────────────────────────────────────────────────

    function setPalette(name) {
        palette.value = name
        localStorage.setItem(KEYS.palette, name)
        applyPalette()
    }

    function applyPalette() {
        const paletteData = PALETTES[palette.value]
        if (!paletteData) return

        // Базовые переменные (sidebar-act, bubble-out, shadow, accent-fg) + светлые акценты
        const vars = { ...paletteData.light }
        // Для тёмной темы переопределяем акцентные цвета
        if (theme.value === 'dark') {
            Object.assign(vars, paletteData.dark)
        }

        // Сначала сбрасываем все управляемые переменные, потом устанавливаем новые
        for (const key of PALETTE_VARS) {
            document.documentElement.style.removeProperty(key)
        }
        for (const [key, value] of Object.entries(vars)) {
            document.documentElement.style.setProperty(key, value)
        }
    }

    // ── Применение темы ────────────────────────────────────────────────────────

    function applyTheme() {
        document.documentElement.setAttribute('data-theme', theme.value)
        if (minimal.value) {
            document.documentElement.classList.add('minimal')
        } else {
            document.documentElement.classList.remove('minimal')
        }
        applyPalette()
    }

    // ── Сброс сессии (выход) ───────────────────────────────────────────────────

    function clearSession() {
        userId.value = null
        userName.value = ''
        authToken.value = null
        avatarPath.value = ''
        localStorage.removeItem(KEYS.userId)
        localStorage.removeItem(KEYS.userName)
        localStorage.removeItem(KEYS.authToken)
        localStorage.removeItem(KEYS.avatarPath)
        userEmail.value = ''
        localStorage.removeItem(KEYS.userEmail)
        // Тема и minimal сохраняются между сессиями
    }

    return {
        userId,
        userName,
        userEmail,
        avatarPath,
        theme,
        minimal,
        palette,
        authToken,
        isAuthenticated,
        setUserId,
        setUserName,
        setUserEmail,
        setAvatarPath,
        setTheme,
        setMinimal,
        setPalette,
        setAuthToken,
        clearSession,
        applyTheme,
    }
})