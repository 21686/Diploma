import { createApp } from 'vue'
import { createPinia } from 'pinia'
import App from './App.vue'
import router from './router/index.js'
import { useSessionStore } from './stores/session.js'

const app = createApp(App)
const pinia = createPinia()

app.use(pinia)
app.use(router)

// Применяем тему до монтирования — без мерцания
const session = useSessionStore()
session.applyTheme()

app.mount('#app')

if ('serviceWorker' in navigator) {
  navigator.serviceWorker.register('/sw.js')
    .then(() => console.log('Service Worker зарегистрирован'))
    .catch((err) => console.error('Service Worker: ошибка регистрации', err))
}