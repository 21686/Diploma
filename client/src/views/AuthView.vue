<template>
  <div class="auth-page">
    <div class="auth-card">
      <div class="logo">
        <div class="logo-icon">
          <svg width="28" height="28" viewBox="0 0 24 24" fill="none"
               stroke="white" stroke-width="2.5" stroke-linecap="round">
            <polyline points="2,12 6,12 8,4 10,20 12,10 14,14 16,12 22,12"
                      stroke-dasharray="400"
                      style="animation: pulseTrace 2s ease forwards;" />
          </svg>
        </div>
        <h1>{{ t('auth.title') }}</h1>
        <p>{{ t('auth.subtitle') }}</p>
      </div>

      <div class="form-group">
        <label for="emailInput">{{ t('auth.email') }}</label>
        <input
          id="emailInput"
          v-model="email"
          type="email"
          :placeholder="t('auth.emailPlaceholder')"
          autocomplete="email"
          @keydown.enter="login"
        />
      </div>

      <div class="form-group">
        <label for="passwordInput">{{ t('auth.password') }}</label>
        <input
          id="passwordInput"
          v-model="password"
          type="password"
          :placeholder="t('auth.passwordPlaceholder')"
          autocomplete="current-password"
          @keydown.enter="login"
        />
      </div>

      <button class="btn-login" :disabled="loading" @click="login">
        {{ loading ? t('auth.loggingIn') : t('auth.login') }}
      </button>

      <div v-if="resultText" :class="['result', resultClass]">
        {{ resultText }}
      </div>

      <div class="card-footer-line">
        Pulse &copy; &nbsp;·&nbsp;
        <a class="change-server-link" @click.prevent="changeServer">{{ t('auth.changeServer') }}</a>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref } from 'vue'
import { useRouter } from 'vue-router'
import { useI18n } from 'vue-i18n'
import { useSessionStore } from '../stores/session.js'
import { getApiBase, clearServerUrl } from '../api.js'

const { t } = useI18n()
const router  = useRouter()
const session = useSessionStore()

const email       = ref('')
const password    = ref('')
const loading     = ref(false)
const resultText  = ref('')
const resultClass = ref('')

async function login() {
  resultText.value  = ''
  resultClass.value = ''

  const trimmedEmail = email.value.trim()
  if (!trimmedEmail || !password.value) {
    resultText.value = t('auth.emptyFields')
    return
  }
  const emailRegex = /^[^\s@]+@[^\s@]+\.[^\s@]+$/
  if (!emailRegex.test(trimmedEmail)) {
    resultText.value = t('auth.invalidEmail')
    return
  }

  loading.value = true
  try {
    const response = await fetch(`${getApiBase()}/auth/login`, {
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
      resultText.value = t('auth.emptyResponse')
      return
    }

    let result
    try {
      result = JSON.parse(rawText)
    } catch {
      resultText.value = t('auth.invalidResponse', { body: rawText.slice(0, 80) })
      return
    }

    if (response.ok && result.token) {
      session.setAuthToken(result.token)
      session.setUserId(result.user_id ?? null)
      session.setUserName(result.full_name ?? '')
      // Email берём из поля ввода — сервер не возвращает его отдельным полем
      session.setUserEmail(trimmedEmail)
      console.log('[Auth] Session saved. userId=', session.userId)

      resultText.value  = t('auth.loginSuccess')
      resultClass.value = 'success'

      setTimeout(() => router.push({ name: 'main' }), 400)
    } else {
      resultText.value = result.error || t('auth.authError')
    }
  } catch (err) {
    console.error('[Auth] Exception:', err)
    if (err.name === 'TypeError' && err.message.includes('fetch')) {
      resultText.value = t('auth.connectFailed')
    } else {
      resultText.value = `${t('common.error')}: ${err.message}`
    }
  } finally {
    loading.value = false
  }
}

function changeServer() {
  clearServerUrl()
  router.push({ name: 'connect' })
}
</script>

<style scoped>
.auth-page {
  min-height: 100vh;
  min-height: 100dvh;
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

.logo h1 {
  font-size: 1.5rem;
  font-weight: 700;
  color: var(--text);
  margin: 0 0 4px;
}

.logo p {
  font-size: 0.875rem;
  color: var(--text-muted);
  margin: 0;
}

.form-group {
  margin-bottom: 18px;
}

.form-group label {
  display: block;
  font-size: 0.875rem;
  font-weight: 500;
  color: var(--text-muted);
  margin-bottom: 6px;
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
  box-sizing: border-box;
}

input[type="email"]:focus,
input[type="password"]:focus {
  border-color: var(--accent);
  box-shadow: 0 0 0 3px var(--accent-glow);
  background: var(--surface);
}

input::placeholder { color: var(--text-muted); opacity: 0.7; }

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

.change-server-link {
  color: var(--accent);
  cursor: pointer;
  text-decoration: none;
}

.change-server-link:hover { text-decoration: underline; }

@keyframes pulseTrace {
  0%   { stroke-dashoffset: 400; }
  100% { stroke-dashoffset: 0; }
}

/* ══════════════════════════════════════════════════════════
   МОБАЙЛ (≤ 768px)
══════════════════════════════════════════════════════════ */
@media (max-width: 768px) {
  .auth-card { padding: 32px 24px; border-radius: var(--radius-sm); }
  .logo h1   { font-size: 1.3rem; }
  .logo-icon { width: 48px; height: 48px; border-radius: 12px; }
}
</style>