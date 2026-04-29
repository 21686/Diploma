import { createApp } from 'vue'
import { createPinia } from 'pinia'
import App from './App.vue'
import router from './router/index.js'
import { useSessionStore } from './stores/session.js'
import { i18n } from './i18n/index.js'

const app = createApp(App)
const pinia = createPinia()

app.use(pinia)
app.use(router)
app.use(i18n)
document.documentElement.setAttribute('lang', i18n.global.locale.value)

// Применяем тему до монтирования — без мерцания
const session = useSessionStore()
session.applyTheme()

app.mount('#app')

if ('serviceWorker' in navigator) {
  navigator.serviceWorker.register('/sw.js')
    .then(() => console.log('Service Worker зарегистрирован'))
    .catch((err) => console.error('Service Worker: ошибка регистрации', err))
}