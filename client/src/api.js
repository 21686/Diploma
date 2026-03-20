// API base URL
// Приоритет: VITE_API_BASE из .env.local → авто-определение по window.location
function getApiBase() {
  if (import.meta.env.VITE_API_BASE) return import.meta.env.VITE_API_BASE

  // Авто-определение: если открыто с localhost → локальный сервер,
  // иначе → тот же хост, порт 50501
  if (typeof window !== 'undefined') {
    const { hostname, protocol } = window.location
    if (hostname === 'localhost' || hostname === '127.0.0.1') {
      return 'http://localhost:50501/api/v1'
    }
    return `${protocol}//${hostname}:50501/api/v1`
  }
  return 'http://localhost:50501/api/v1'
}

export const API_BASE = getApiBase()
