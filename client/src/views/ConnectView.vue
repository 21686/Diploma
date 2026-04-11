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
        <h1>Pulse</h1>
        <p>Подключение к серверу</p>
      </div>

      <div class="form-group">
        <label for="serverInput">Адрес сервера</label>
        <input
          id="serverInput"
          v-model="serverUrl"
          type="url"
          placeholder="http://192.168.1.100 или https://pulse.company.ru"
          autocomplete="off"
          @keydown.enter="connect"
        />
      </div>

      <button class="btn-login" :disabled="loading" @click="connect">
        {{ loading ? 'Проверка...' : 'Подключиться' }}
      </button>

      <div v-if="resultText" :class="['result', resultClass]">
        {{ resultText }}
      </div>

      <div class="hint">
        <p>Адрес вводится без порта — сервер Pulse автоматически принимает запросы.</p>
        <p>Примеры: <code>http://192.168.1.100</code>, <code>https://pulse.company.ru</code></p>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref } from 'vue'
import { useRouter } from 'vue-router'
import { setServerUrl } from '../api.js'

const router = useRouter()

const serverUrl   = ref('')
const loading     = ref(false)
const resultText  = ref('')
const resultClass = ref('')

async function connect() {
  resultText.value  = ''
  resultClass.value = ''

  const raw = serverUrl.value.trim().replace(/\/$/, '')
  if (!raw) {
    resultText.value = 'Введите адрес сервера'
    return
  }

  if (!raw.startsWith('http://') && !raw.startsWith('https://')) {
    resultText.value = 'Адрес должен начинаться с http:// или https://'
    return
  }

  loading.value = true
  try {
    const response = await fetch(`${raw}/api/v1/ping`, {
      signal: AbortSignal.timeout(5000),
    })

    if (!response.ok) {
      resultText.value = `Сервер ответил с ошибкой (код ${response.status})`
      return
    }

    const data = await response.json()
    if (data.app !== 'pulse') {
      resultText.value = 'Сервер ответил, но это не Pulse (неверный ответ на ping)'
      return
    }

    await setServerUrl(raw)
    resultText.value  = 'Подключено! Переход к входу...'
    resultClass.value = 'success'
    setTimeout(() => router.push({ name: 'auth' }), 600)
  } catch (err) {
    if (err.name === 'TimeoutError' || err.name === 'AbortError') {
      resultText.value = 'Сервер не отвечает (таймаут 5 сек). Проверьте адрес и доступность сервера.'
    } else if (err.name === 'TypeError') {
      resultText.value = 'Не удалось подключиться. Проверьте адрес и доступность сервера.'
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
  max-width: 460px;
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

input[type="url"] {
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

input[type="url"]:focus {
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

.hint {
  margin-top: 24px;
  padding-top: 20px;
  border-top: 1px solid var(--border);
  font-size: 0.78rem;
  color: var(--text-muted);
  line-height: 1.6;
}

.hint p { margin: 0 0 4px; }

.hint code {
  background: var(--surface-alt);
  border-radius: 4px;
  padding: 1px 5px;
  font-size: 0.78rem;
  color: var(--accent);
}

@keyframes pulseTrace {
  0%   { stroke-dashoffset: 400; }
  100% { stroke-dashoffset: 0; }
}

@media (max-width: 768px) {
  .auth-card { padding: 32px 24px; border-radius: var(--radius-sm); }
  .logo h1   { font-size: 1.3rem; }
}
</style>
