// API base URL
// Priority: VITE_API_BASE → server client_config.json → auto-detect from window.location

function autoDetectBase() {
  if (typeof window === 'undefined') return 'http://localhost:50501/api/v1'
  const { hostname, protocol } = window.location
  if (hostname === 'localhost' || hostname === '127.0.0.1') {
    return 'http://localhost:50501/api/v1'
  }
  if (protocol === 'https:') return `https://${hostname}/api/v1`
  return `http://${hostname}:50501/api/v1`
}

let _apiBase = import.meta.env.VITE_API_BASE || autoDetectBase()

// Async update from server-side config (non-blocking, best-effort)
if (!import.meta.env.VITE_API_BASE) {
  fetch(`${autoDetectBase()}/client-config`, {
    signal: AbortSignal.timeout(2000)
  })
    .then(r => r.json())
    .then(d => { if (d.api_base) _apiBase = d.api_base })
    .catch(() => {})
}

export function getApiBase() { return _apiBase }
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
