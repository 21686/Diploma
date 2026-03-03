<template>
  <div class="auth-page">
    <div class="auth-card">
      <!-- Логотип -->
      <div class="logo">
        <div class="logo-icon">
          <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"
               stroke-linecap="round" stroke-linejoin="round">
            <polyline points="2,12 6,12 8,4 10,20 12,10 14,14 16,12 22,12" />
          </svg>
        </div>
        <svg class="logo-pulse-line" viewBox="0 0 280 24" preserveAspectRatio="none">
          <polyline class="pulse-trace"
            points="0,12 60,12 80,3 95,21 110,1 125,23 140,12 280,12"
            fill="none" stroke="currentColor" stroke-width="2"
            stroke-linecap="round" stroke-linejoin="round" />
        </svg>
        <h1>Pulse</h1>
        <p>Корпоративный портал</p>
      </div>

      <!-- Форма -->
      <div class="form-group">
        <label for="emailInput">Email</label>
        <input
          id="emailInput"
          v-model="email"
          type="email"
          placeholder="you@tehnosfera.ru"
          autocomplete="email"
          @keydown.enter="login"
        />
      </div>

      <div class="form-group">
        <label for="passwordInput">Пароль</label>
        <input
          id="passwordInput"
          v-model="password"
          type="password"
          placeholder="••••••••"
          autocomplete="current-password"
          @keydown.enter="login"
        />
      </div>

      <button class="btn-login" :disabled="loading" @click="login">
        {{ loading ? 'Вход...' : 'Войти' }}
      </button>

      <div v-if="resultText" :class="['result', resultClass]">
        {{ resultText }}
      </div>

      <div class="card-footer-line">Pulse &copy;</div>
    </div>
  </div>
</template>

<script setup>
import { ref } from 'vue'
import { useRouter } from 'vue-router'
import { useSessionStore } from '../stores/session.js'

const router  = useRouter()
const session = useSessionStore()

const email      = ref('')
const password   = ref('')
const loading    = ref(false)
const resultText = ref('')
const resultClass = ref('')

async function login() {
  resultText.value  = ''
  resultClass.value = ''

  // ── Клиентская валидация ────────────────────────────────────────────────
  const trimmedEmail = email.value.trim()
  if (!trimmedEmail || !password.value) {
    resultText.value = 'Пожалуйста, заполните все поля'
    return
  }
  const emailRegex = /^[^\s@]+@[^\s@]+\.[^\s@]+$/
  if (!emailRegex.test(trimmedEmail)) {
    resultText.value = 'Некорректный формат email'
    return
  }

  // ── Запрос к серверу ────────────────────────────────────────────────────
  loading.value = true
  try {
    const response = await fetch('http://localhost:50501/api/v1/auth/login', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({
        requestType: 'authRequest',
        email: trimmedEmail,
        password: password.value,
      }),
    })

    const rawText = await response.text()
    console.log('[Auth] HTTP status:', response.status)
    console.log('[Auth] Raw body:', rawText)

    if (!rawText || rawText.trim() === '') {
      resultText.value = 'Сервер вернул пустой ответ. Пересоберите проект.'
      return
    }

    let result
    try {
      result = JSON.parse(rawText)
    } catch {
      resultText.value = 'Некорректный ответ сервера: ' + rawText.slice(0, 80)
      return
    }

    if (response.ok && result.token) {
      session.setAuthToken(result.token)
      session.setUserId(result.user_id ?? null)
      session.setUserName(result.full_name ?? '')
      session.setUserEmail(data.email)
      console.log('[Auth] Session saved. userId=', session.userId)

      resultText.value  = 'Успешный вход! Перенаправление...'
      resultClass.value = 'success'

      setTimeout(() => router.push({ name: 'main' }), 400)
    } else {
      resultText.value = result.error || 'Ошибка аутентификации'
    }
  } catch (err) {
    console.error('[Auth] Exception:', err)
    if (err.name === 'TypeError' && err.message.includes('fetch')) {
      resultText.value = 'Не удалось подключиться к серверу (порт 50501)'
    } else {
      resultText.value = 'Ошибка: ' + err.message
    }
  } finally {
    loading.value = false
  }
}
</script>

<style scoped>
.auth-page {
  min-height: 100vh;
  display: flex;
  align-items: center;
  justify-content: center;
  background: var(--bg);
  padding: 20px;
  position: relative;
}

.auth-page::before {
  content: '';
  position: fixed;
  inset: 0;
  background:
    radial-gradient(ellipse 60% 50% at 20% 50%, var(--accent-glow) 0%, transparent 70%),
    radial-gradient(ellipse 40% 40% at 80% 30%, var(--accent-glow) 0%, transparent 70%);
  pointer-events: none;
  z-index: 0;
}

.auth-card {
  position: relative;
  z-index: 1;
  background: var(--surface);
  border-radius: var(--radius);
  box-shadow: var(--shadow);
  padding: 48px 40px;
  width: 100%;
  max-width: 420px;
  border: 1px solid var(--border);
  transition: background var(--transition), box-shadow var(--transition);
}

/* ── Логотип ── */
.logo {
  text-align: center;
  margin-bottom: 36px;
}

.logo-icon {
  width: 56px;
  height: 56px;
  background: var(--accent);
  border-radius: 16px;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  margin-bottom: 16px;
  box-shadow: 0 4px 16px var(--accent-glow);
}

.logo-icon svg {
  width: 32px;
  height: 32px;
  color: white;
}

.logo-pulse-line {
  width: 100%;
  height: 24px;
  color: var(--accent);
  opacity: 0.4;
  margin-bottom: 12px;
}

.logo h1 {
  font-size: 1.8rem;
  font-weight: 700;
  color: var(--text);
  letter-spacing: -0.02em;
}

.logo p {
  font-size: 0.875rem;
  color: var(--text-muted);
  margin-top: 4px;
}

/* ── Форма ── */
.form-group {
  margin-bottom: 20px;
}

label {
  display: block;
  font-size: 0.875rem;
  font-weight: 600;
  color: var(--text-muted);
  margin-bottom: 8px;
  text-transform: uppercase;
  letter-spacing: 0.05em;
}

input[type="email"],
input[type="password"] {
  width: 100%;
  padding: 12px 16px;
  border: 1.5px solid var(--border);
  border-radius: var(--radius-sm);
  background: var(--surface-alt);
  color: var(--text);
  font-size: 1rem;
  outline: none;
  transition: border-color var(--transition), background var(--transition), box-shadow var(--transition);
}

input[type="email"]:focus,
input[type="password"]:focus {
  border-color: var(--accent);
  box-shadow: 0 0 0 3px var(--accent-glow);
  background: var(--surface);
}

input::placeholder { color: var(--text-muted); opacity: 0.7; }

/* ── Кнопка ── */
.btn-login {
  width: 100%;
  padding: 13px;
  background: var(--accent);
  color: white;
  border: none;
  border-radius: var(--radius-sm);
  font-size: 1rem;
  font-weight: 600;
  cursor: pointer;
  margin-top: 8px;
  transition: background var(--transition), box-shadow var(--transition), transform var(--transition);
}

.btn-login:hover:not(:disabled) {
  background: var(--accent-hover);
  box-shadow: 0 4px 16px var(--accent-glow);
  transform: translateY(-1px);
}

.btn-login:active:not(:disabled) { transform: translateY(0); }

.btn-login:disabled {
  opacity: 0.6;
  cursor: not-allowed;
}

/* ── Результат ── */
.result {
  min-height: 20px;
  margin-top: 16px;
  font-size: 0.875rem;
  color: var(--danger);
  text-align: center;
  padding: 0 4px;
}

.result.success { color: #16a34a; }

.card-footer-line {
  margin-top: 32px;
  padding-top: 20px;
  border-top: 1px solid var(--border);
  text-align: center;
  font-size: 0.8rem;
  color: var(--text-muted);
}

/* ── Heartbeat animation ── */
@keyframes pulseTrace {
  0%   { stroke-dashoffset: 400; }
  100% { stroke-dashoffset: 0; }
}

.pulse-trace {
  stroke-dasharray: 400;
  stroke-dashoffset: 400;
  animation: pulseTrace 2s ease-in-out infinite;
}
</style>