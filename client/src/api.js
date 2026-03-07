// API base URL — задаётся через переменную окружения VITE_API_BASE
// Для локальной разработки: http://localhost:50501/api/v1
// Для удалённого сервера: http://<SERVER_IP>:50501/api/v1
export const API_BASE = import.meta.env.VITE_API_BASE || 'http://localhost:50501/api/v1'
