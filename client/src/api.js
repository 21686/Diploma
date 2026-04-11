// API base URL
// Priority: localStorage('pulse_server_url') → VITE_API_BASE → autoDetectBase()

function autoDetectBase() {
  if (typeof window === 'undefined') return 'http://localhost:50501/api/v1'
  const { hostname, protocol } = window.location
  if (hostname === 'localhost' || hostname === '127.0.0.1') {
    return 'http://localhost:50501/api/v1'
  }
  if (protocol === 'https:') return `https://${hostname}/api/v1`
  return `http://${hostname}:50501/api/v1`
}

function resolveApiBase() {
  if (typeof window !== 'undefined') {
    const saved = localStorage.getItem('pulse_server_url')
    if (saved) return saved.replace(/\/$/, '') + '/api/v1'
  }
  if (import.meta.env.VITE_API_BASE) return import.meta.env.VITE_API_BASE
  return autoDetectBase()
}

let _apiBase = resolveApiBase()

// Non-blocking update from server-side config (only when no manual override)
if (!import.meta.env.VITE_API_BASE && typeof window !== 'undefined' && !localStorage.getItem('pulse_server_url')) {
  fetch(`${autoDetectBase()}/client-config`, {
    signal: AbortSignal.timeout(2000)
  })
    .then(r => r.json())
    .then(d => { if (d.api_base) _apiBase = d.api_base })
    .catch(() => {})
}

export function getApiBase() { return _apiBase }

// Called by ConnectView when user saves a new server URL
export function setServerUrl(url) {
  const base = url.replace(/\/$/, '') + '/api/v1'
  localStorage.setItem('pulse_server_url', url.replace(/\/$/, ''))
  _apiBase = base
}

export function clearServerUrl() {
  localStorage.removeItem('pulse_server_url')
  _apiBase = autoDetectBase()
}

export const API_BASE = new Proxy({}, {
  get(_, prop) {
    const s = _apiBase
    if (prop === Symbol.toPrimitive) return () => s
    if (prop === 'toString' || prop === 'valueOf') return () => s
    if (prop === 'length') return s.length
    const v = s[prop]
    return typeof v === 'function' ? v.bind(s) : v
  }
})
