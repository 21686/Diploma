// API base URL
// Priority: Tauri Store / localStorage('pulse_server_url') → VITE_API_BASE → autoDetectBase()

const SERVER_URL_KEY = 'pulse_server_url'

// Detect if running inside Tauri desktop app
const isTauri = typeof window !== 'undefined' && '__TAURI_INTERNALS__' in window

function autoDetectBase() {
    if (typeof window === 'undefined') return 'http://localhost:50501/api/v1'
    const { hostname, protocol } = window.location
    if (hostname === 'localhost' || hostname === '127.0.0.1') {
        return 'http://localhost:50501/api/v1'
    }
    if (protocol === 'https:') return `https://${hostname}/api/v1`
    return `http://${hostname}:50501/api/v1`
}

function readLocalServerUrl() {
    if (typeof window === 'undefined') return null
    return localStorage.getItem(SERVER_URL_KEY)
}

function resolveApiBase() {
    const saved = readLocalServerUrl()
    if (saved) return saved.replace(/\/$/, '') + '/api/v1'
    if (import.meta.env.VITE_API_BASE) return import.meta.env.VITE_API_BASE
    return autoDetectBase()
}

let _apiBase = resolveApiBase()

// Async init: load from Tauri Store if available (overrides localStorage)
if (isTauri) {
    import('@tauri-apps/plugin-store').then(({ Store }) => {
        const store = new Store('pulse.json')
        store.get(SERVER_URL_KEY).then((value) => {
            if (value && typeof value === 'string') {
                // Sync to localStorage so the rest of the app works uniformly
                localStorage.setItem(SERVER_URL_KEY, value)
                _apiBase = value.replace(/\/$/, '') + '/api/v1'
            }
        }).catch(() => { })
    }).catch(() => { })
}

// Non-blocking update from server-side config (only when no manual override)
if (!import.meta.env.VITE_API_BASE && typeof window !== 'undefined' && !readLocalServerUrl()) {
    fetch(`${autoDetectBase()}/client-config`, {
        signal: AbortSignal.timeout(2000)
    })
        .then(r => r.json())
        .then(d => { if (d.api_base) _apiBase = d.api_base })
        .catch(() => { })
}

export function getApiBase() { return _apiBase }

// fetch-обёртка для запросов к API: добавляет Authorization: Bearer <token>.
// Сервер требует токен на всех защищённых эндпоинтах (requireAuth),
// поэтому обращения к API из приложения должны идти через apiFetch.
export function apiFetch(url, options = {}) {
    const token = localStorage.getItem('pulse_auth_token')
    const headers = { ...(options.headers || {}) }
    if (token) headers['Authorization'] = `Bearer ${token}`
    return fetch(url, { ...options, headers })
}

// Save server URL to both localStorage and Tauri Store (if available)
export async function setServerUrl(url) {
    const clean = url.replace(/\/$/, '')
    localStorage.setItem(SERVER_URL_KEY, clean)
    _apiBase = clean + '/api/v1'

    if (isTauri) {
        try {
            const { Store } = await import('@tauri-apps/plugin-store')
            const store = new Store('pulse.json')
            await store.set(SERVER_URL_KEY, clean)
            await store.save()
        } catch (_) { }
    }
}

export async function clearServerUrl() {
    localStorage.removeItem(SERVER_URL_KEY)
    _apiBase = autoDetectBase()

    if (isTauri) {
        try {
            const { Store } = await import('@tauri-apps/plugin-store')
            const store = new Store('pulse.json')
            await store.delete(SERVER_URL_KEY)
            await store.save()
        } catch (_) { }
    }
}
