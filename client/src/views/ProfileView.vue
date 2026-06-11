<template>
  <div class="page-layout">

    <!-- Глобальный сайдбар -->
    <AppSidebar />

    <!-- Основная область профиля -->
    <div class="profile-page">

      <!-- Шапка с кнопкой назад -->
      <header class="profile-header">
        <router-link to="/main" class="back-btn">
          <svg width="16" height="16" viewBox="0 0 24 24" fill="none"
               stroke="currentColor" stroke-width="2.2">
            <line x1="19" y1="12" x2="5" y2="12"/>
            <polyline points="12 19 5 12 12 5"/>
          </svg>
          {{ t('common.backToMain') }}
        </router-link>
        <h1 class="profile-title">{{ t('profile.title') }}</h1>
      </header>

      <!-- Контент профиля -->
      <div class="profile-content">

        <!-- Карточка пользователя -->
        <div class="profile-card">
          <div class="avatar-wrap">
            <div class="avatar" :style="avatarBgStyle" @click="triggerAvatarUpload" :title="t('profile.changeAvatar')">
              <img v-if="profile.avatar_path" :src="`${API_BASE}/files/rawdownload?path=${encodeURIComponent(profile.avatar_path)}&user_id=${session.userId}`" class="avatar-img" :alt="t('profile.changeAvatar')" />
              <span v-else>{{ avatarLetters }}</span>
              <div class="avatar-overlay">
                <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                  <path d="M23 19a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4l2-3h6l2 3h4a2 2 0 0 1 2 2z"/>
                  <circle cx="12" cy="13" r="4"/>
                </svg>
              </div>
            </div>
            <input ref="avatarInputRef" type="file" accept="image/*" class="avatar-file-input" @change="uploadAvatar" />
          </div>

          <div class="user-info">
            <div v-if="isLoading" class="loading-text">{{ t('common.loading') }}</div>
            <template v-else>
              <h2 class="user-name">{{ profile.full_name || session.userName || '—' }}</h2>
              <p class="user-position">{{ profile.position || '' }}</p>
              <p class="user-email">{{ profile.email || session.userEmail || '' }}</p>
            </template>
          </div>
        </div>

        <!-- Детали профиля -->
        <div v-if="!isLoading && profile.full_name" class="info-section">
          <h3 class="section-title">{{ t('profile.info') }}</h3>
          <div class="info-grid">
            <div class="info-row" v-if="profile.full_name">
              <span class="info-label">{{ t('profile.fullName') }}</span>
              <span class="info-value">{{ profile.full_name }}</span>
            </div>
            <div class="info-row" v-if="profile.email">
              <span class="info-label">{{ t('profile.email') }}</span>
              <span class="info-value">{{ profile.email }}</span>
            </div>
            <div class="info-row" v-if="profile.position">
              <span class="info-label">{{ t('profile.position') }}</span>
              <span class="info-value">{{ profile.position }}</span>
            </div>
            <div class="info-row" v-if="profile.status">
              <span class="info-label">{{ t('profile.status') }}</span>
              <span class="info-value status-badge" :class="profile.status">
                {{ profile.status }}
              </span>
            </div>
          </div>
        </div>

        <!-- Смена пароля -->
        <div class="settings-section">
          <h3 class="section-title">{{ t('profile.security') }}</h3>

          <div class="password-form">
            <div class="pw-field">
              <label class="pw-label">{{ t('profile.currentPassword') }}</label>
              <input
                type="password"
                class="pw-input"
                v-model="pwCurrent"
                :placeholder="t('profile.currentPassword')"
              />
            </div>
            <div class="pw-field">
              <label class="pw-label">{{ t('profile.newPassword') }}</label>
              <input
                type="password"
                class="pw-input"
                v-model="pwNew"
                :placeholder="t('profile.newPassword')"
              />
            </div>
            <div class="pw-field">
              <label class="pw-label">{{ t('profile.confirmPassword') }}</label>
              <input
                type="password"
                class="pw-input"
                v-model="pwConfirm"
                :placeholder="t('profile.confirmPassword')"
              />
            </div>
            <div v-if="pwError" class="pw-error">{{ pwError }}</div>
            <div v-if="pwSuccess" class="pw-success">{{ pwSuccess }}</div>
            <button class="pw-btn" :disabled="pwLoading" @click="changePassword">
              {{ pwLoading ? t('common.loading') : t('profile.changePassword') }}
            </button>
          </div>
        </div>

        <!-- Настройки внешнего вида -->
        <div class="settings-section">
          <h3 class="section-title">{{ t('profile.appearance') }}</h3>

          <!-- Язык интерфейса -->
          <div class="setting-row">
            <div class="setting-info">
              <span class="setting-name">{{ t('profile.language') }}</span>
              <span class="setting-desc">{{ t('profile.language') }}</span>
            </div>
            <div class="theme-toggle">
              <button
                class="theme-btn"
                :class="{ active: currentLocale === 'ru' }"
                @click="changeLocale('ru')"
              >
                {{ t('profile.languageRu') }}
              </button>
              <button
                class="theme-btn"
                :class="{ active: currentLocale === 'en' }"
                @click="changeLocale('en')"
              >
                {{ t('profile.languageEn') }}
              </button>
            </div>
          </div>

          <div class="setting-row">
            <div class="setting-info">
              <span class="setting-name">{{ t('profile.theme') }}</span>
              <span class="setting-desc">{{ t('profile.theme') }}</span>
            </div>
            <div class="theme-toggle">
              <button
                class="theme-btn"
                :class="{ active: session.theme === 'light' }"
                @click="session.setTheme('light')"
              >
                <svg width="14" height="14" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="2">
                  <circle cx="12" cy="12" r="5"/>
                  <line x1="12" y1="1" x2="12" y2="3"/>
                  <line x1="12" y1="21" x2="12" y2="23"/>
                  <line x1="4.22" y1="4.22" x2="5.64" y2="5.64"/>
                  <line x1="18.36" y1="18.36" x2="19.78" y2="19.78"/>
                  <line x1="1" y1="12" x2="3" y2="12"/>
                  <line x1="21" y1="12" x2="23" y2="12"/>
                  <line x1="4.22" y1="19.78" x2="5.64" y2="18.36"/>
                  <line x1="18.36" y1="5.64" x2="19.78" y2="4.22"/>
                </svg>
                {{ t('profile.themeLight') }}
              </button>
              <button
                class="theme-btn"
                :class="{ active: session.theme === 'dark' }"
                @click="session.setTheme('dark')"
              >
                <svg width="14" height="14" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="2">
                  <path d="M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79z"/>
                </svg>
                {{ t('profile.themeDark') }}
              </button>
            </div>
          </div>

          <div class="setting-row">
            <div class="setting-info">
              <span class="setting-name">{{ t('profile.minimal') }}</span>
              <span class="setting-desc">{{ t('profile.minimal') }}</span>
            </div>
            <button
              class="toggle-btn"
              :class="{ on: session.minimal }"
              @click="session.setMinimal(!session.minimal)"
            >
              <span class="toggle-knob" />
            </button>
          </div>

          <div class="setting-row palette-row">
            <div class="setting-info">
              <span class="setting-name">{{ t('profile.palette') }}</span>
              <span class="setting-desc">{{ t('profile.palette') }}</span>
            </div>
            <button class="palette-trigger" @click="showPalettePicker = !showPalettePicker">
              <span class="palette-trigger-swatch" :style="{ background: currentSwatch }" />
              <svg width="12" height="12" viewBox="0 0 24 24" fill="none"
                   stroke="currentColor" stroke-width="2.5"
                   :style="{ transform: showPalettePicker ? 'rotate(180deg)' : '', transition: 'transform 0.2s' }">
                <polyline points="6 9 12 15 18 9"/>
              </svg>
            </button>
          </div>

          <div v-if="showPalettePicker" class="palette-picker">
            <button
              v-for="item in PALETTE_LIST"
              :key="item.id"
              class="palette-swatch-btn"
              :class="{ active: session.palette === item.id }"
              :title="item.label"
              @click="session.setPalette(item.id)"
            >
              <span class="palette-swatch" :style="{ background: item.swatch }" />
              <span class="palette-label">{{ item.label }}</span>
            </button>
          </div>
        </div>

        <!-- Выход -->
        <div class="danger-section">
          <button class="logout-btn" @click="logout">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none"
                 stroke="currentColor" stroke-width="2">
              <path d="M9 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h4"/>
              <polyline points="16 17 21 12 16 7"/>
              <line x1="21" y1="12" x2="9" y2="12"/>
            </svg>
            {{ t('profile.logout') }}
          </button>
        </div>

      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, computed, onMounted } from 'vue'
import { useRouter } from 'vue-router'
import { useI18n } from 'vue-i18n'
import { useSessionStore, PALETTES } from '../stores/session.js'
import AppSidebar from '../components/AppSidebar.vue'
import { getApiBase, apiFetch } from '../api.js'
import { setAppLocale } from '../i18n/index.js'

const API_BASE = getApiBase()
const { t, locale } = useI18n()
const currentLocale = computed(() => locale.value)

function changeLocale(newLocale) {
  setAppLocale(newLocale)
}

const router  = useRouter()
const session = useSessionStore()

const PALETTE_LIST = Object.entries(PALETTES).map(([id, data]) => ({
  id,
  label:  data.label,
  swatch: data.swatch,
}))

const showPalettePicker = ref(false)
const currentSwatch = computed(() => PALETTES[session.palette]?.swatch ?? '#7c3aed')

const profile        = ref({})
const isLoading      = ref(true)
const avatarInputRef = ref(null)
const avatarUploading = ref(false)

// Change password
const pwCurrent = ref('')
const pwNew     = ref('')
const pwConfirm = ref('')
const pwError   = ref('')
const pwSuccess = ref('')
const pwLoading = ref(false)

const avatarBgStyle = computed(() =>
  profile.value.avatar_path ? { background: 'transparent' } : {}
)

function triggerAvatarUpload() {
  avatarInputRef.value?.click()
}

async function uploadAvatar(event) {
  const file = event.target.files?.[0]
  if (!file) return
  avatarUploading.value = true
  try {
    const formData = new FormData()
    formData.append('user_id', String(session.userId))
    formData.append('avatar', file)
    const res = await apiFetch(`${API_BASE}/profile/avatar`, { method: 'POST', body: formData })
    const data = await res.json()
    if (!res.ok || data.error) {
      pwError.value = data.error || t('profile.avatarUploadError')
      return
    }
    profile.value.avatar_path = data.avatar_path
    session.setAvatarPath(data.avatar_path || '')
  } catch {
    pwError.value = t('auth.connectionError')
  } finally {
    avatarUploading.value = false
    event.target.value = ''
  }
}

const avatarLetters = computed(() => {
  const name = profile.value.full_name || session.userName || ''
  return name
    .split(' ')
    .slice(0, 2)
    .map(w => w[0] || '')
    .join('')
    .toUpperCase() || '?'
})

async function loadProfile() {
  if (!session.userId) { isLoading.value = false; return }
  try {
    const res = await apiFetch(`${API_BASE}/profile?user_id=${session.userId}`)
    if (!res.ok) { throw new Error('Ошибка загрузки профиля') }
    profile.value = await res.json()
    session.setAvatarPath(profile.value.avatar_path || '')
  } catch (err) {
    console.error('[Profile]', err)
  } finally {
    isLoading.value = false
  }
}

async function changePassword() {
  pwError.value   = ''
  pwSuccess.value = ''

  if (!pwCurrent.value || !pwNew.value || !pwConfirm.value) {
    pwError.value = t('auth.emptyFields')
    return
  }
  if (pwNew.value !== pwConfirm.value) {
    pwError.value = t('profile.passwordMismatch')
    return
  }
  if (pwNew.value.length < 4) {
    pwError.value = t('profile.passwordError')
    return
  }

  pwLoading.value = true
  try {
    const res = await apiFetch(`${API_BASE}/profile/change-password`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({
        user_id: session.userId,
        current_password: pwCurrent.value,
        new_password: pwNew.value
      })
    })
    const data = await res.json()
    if (!res.ok || data.error) {
      pwError.value = data.error || t('profile.passwordError')
    } else {
      pwSuccess.value = t('profile.passwordChanged')
      pwCurrent.value = ''
      pwNew.value     = ''
      pwConfirm.value = ''
    }
  } catch {
    pwError.value = t('auth.connectionError')
  } finally {
    pwLoading.value = false
  }
}

function logout() {
  session.clearSession()
  router.push({ name: 'auth' })
}

onMounted(loadProfile)
</script>

<style scoped>
.page-layout {
  display: flex;
  height: 100vh;
  height: 100dvh;
  overflow: hidden;
  background: var(--bg);
}

.profile-page {
  flex: 1;
  display: flex;
  flex-direction: column;
  overflow: hidden;
}

/* Шапка */
.profile-header {
  display: flex;
  align-items: center;
  gap: 20px;
  padding: 20px 32px 16px;
  border-bottom: 1px solid var(--border);
  background: var(--surface);
  flex-shrink: 0;
}

.back-btn {
  display: flex;
  align-items: center;
  gap: 6px;
  color: var(--text-muted);
  text-decoration: none;
  font-size: 13px;
  font-weight: 500;
  padding: 6px 10px;
  border-radius: var(--radius-sm);
  transition: color var(--transition), background var(--transition);
}
.back-btn:hover {
  color: var(--accent);
  background: rgba(124, 58, 237, 0.07);
}

.profile-title {
  font-size: 18px;
  font-weight: 600;
  color: var(--text);
  margin: 0;
}

/* Контент */
.profile-content {
  flex: 1;
  overflow-y: auto;
  padding: 28px 32px;
  display: flex;
  flex-direction: column;
  gap: 24px;
  max-width: 640px;
}

/* Карточка */
.profile-card {
  display: flex;
  align-items: center;
  gap: 20px;
  padding: 24px;
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: var(--radius);
  box-shadow: var(--shadow);
}

.avatar-wrap { flex-shrink: 0; position: relative; }

.avatar {
  width: 72px;
  height: 72px;
  border-radius: 50%;
  background: var(--accent);
  color: #fff;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 24px;
  font-weight: 700;
  letter-spacing: 0.02em;
  box-shadow: 0 4px 16px rgba(124, 58, 237, 0.3);
  cursor: pointer;
  overflow: hidden;
  position: relative;
}

.avatar-img {
  width: 100%;
  height: 100%;
  object-fit: cover;
  border-radius: 50%;
}

.avatar-overlay {
  position: absolute;
  inset: 0;
  border-radius: 50%;
  background: rgba(0, 0, 0, 0.45);
  display: flex;
  align-items: center;
  justify-content: center;
  opacity: 0;
  transition: opacity 0.15s;
}
.avatar:hover .avatar-overlay { opacity: 1; }

.avatar-file-input {
  display: none;
}

.user-info { flex: 1; }
.loading-text { color: var(--text-muted); font-size: 14px; }
.user-name { font-size: 20px; font-weight: 700; color: var(--text); margin: 0 0 4px; }
.user-position { font-size: 14px; color: var(--accent); margin: 0 0 4px; font-weight: 500; }
.user-email { font-size: 13px; color: var(--text-muted); margin: 0; }

/* Информация */
.info-section,
.settings-section,
.danger-section {
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: var(--radius);
  padding: 20px 24px;
}

.section-title {
  font-size: 13px;
  font-weight: 600;
  text-transform: uppercase;
  letter-spacing: 0.06em;
  color: var(--text-muted);
  margin: 0 0 16px;
}

.info-grid { display: flex; flex-direction: column; gap: 12px; }

.info-row {
  display: flex;
  align-items: baseline;
  gap: 16px;
}
.info-label {
  width: 100px;
  flex-shrink: 0;
  font-size: 13px;
  color: var(--text-muted);
}
.info-value {
  font-size: 14px;
  color: var(--text);
}

.status-badge {
  display: inline-block;
  padding: 2px 10px;
  border-radius: 20px;
  font-size: 12px;
  font-weight: 500;
}
.status-badge.работает {
  background: rgba(22,163,74,0.12);
  color: #16a34a;
}
.status-badge.уволен {
  background: rgba(220,38,38,0.1);
  color: var(--danger, #dc2626);
}

/* Настройки */
.setting-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 16px;
  padding: 12px 0;
  border-bottom: 1px solid var(--border);
}
.setting-row:last-child { border-bottom: none; padding-bottom: 0; }
.setting-row:first-of-type { padding-top: 0; }

.setting-info { display: flex; flex-direction: column; gap: 3px; }
.setting-name { font-size: 14px; font-weight: 500; color: var(--text); }
.setting-desc { font-size: 12px; color: var(--text-muted); }

.theme-toggle { display: flex; gap: 6px; }

.theme-btn {
  display: flex;
  align-items: center;
  gap: 6px;
  padding: 7px 14px;
  border-radius: var(--radius-sm);
  border: 1.5px solid var(--border);
  background: var(--surface-alt);
  color: var(--text-muted);
  font-size: 13px;
  font-weight: 500;
  cursor: pointer;
  font-family: inherit;
  transition: all var(--transition);
}
.theme-btn:hover { border-color: var(--accent); color: var(--accent); }
.theme-btn.active {
  border-color: var(--accent);
  background: var(--accent);
  color: #fff;
}

/* Toggle switch */
.toggle-btn {
  width: 44px;
  height: 24px;
  border-radius: 12px;
  border: none;
  background: var(--border);
  cursor: pointer;
  position: relative;
  transition: background var(--transition);
  flex-shrink: 0;
}
.toggle-btn.on { background: var(--accent); }

.toggle-knob {
  position: absolute;
  top: 3px;
  left: 3px;
  width: 18px;
  height: 18px;
  border-radius: 50%;
  background: #fff;
  transition: transform var(--transition);
  box-shadow: 0 1px 4px rgba(0,0,0,0.2);
}
.toggle-btn.on .toggle-knob { transform: translateX(20px); }

/* Палитра */
.palette-row { align-items: center; }

.palette-trigger {
  display: flex;
  align-items: center;
  gap: 6px;
  padding: 7px 12px;
  border-radius: var(--radius-sm);
  border: 1.5px solid var(--border);
  background: var(--surface-alt);
  color: var(--text-muted);
  cursor: pointer;
  font-family: inherit;
  transition: border-color var(--transition);
}
.palette-trigger:hover { border-color: var(--accent); }

.palette-trigger-swatch {
  width: 14px;
  height: 14px;
  border-radius: 50%;
  flex-shrink: 0;
}

.palette-picker {
  display: flex;
  gap: 8px;
  flex-wrap: wrap;
  padding: 12px 0 4px;
  border-top: 1px solid var(--border);
}

.palette-swatch-btn {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 6px;
  padding: 10px 14px;
  border-radius: var(--radius-sm);
  border: 1.5px solid var(--border);
  background: var(--surface-alt);
  cursor: pointer;
  font-family: inherit;
  transition: border-color var(--transition), background var(--transition);
}
.palette-swatch-btn:hover { border-color: var(--accent); }
.palette-swatch-btn.active {
  border-color: var(--accent);
  background: var(--accent-glow);
}

.palette-swatch {
  width: 22px;
  height: 22px;
  border-radius: 50%;
  flex-shrink: 0;
  box-shadow: 0 1px 4px rgba(0,0,0,0.2);
}

.palette-label {
  font-size: 11px;
  color: var(--text-muted);
  white-space: nowrap;
}
.palette-swatch-btn.active .palette-label { color: var(--text); }

/* Выход */
.logout-btn {
  display: flex;
  align-items: center;
  gap: 8px;
  background: none;
  border: 1.5px solid var(--danger, #dc2626);
  border-radius: var(--radius-sm);
  color: var(--danger, #dc2626);
  padding: 9px 18px;
  font-size: 13px;
  font-weight: 500;
  cursor: pointer;
  font-family: inherit;
  transition: all var(--transition);
}
.logout-btn:hover {
  background: rgba(220,38,38,0.08);
}

/* Смена пароля */
.password-form {
  display: flex;
  flex-direction: column;
  gap: 14px;
}

.pw-field {
  display: flex;
  flex-direction: column;
  gap: 5px;
}

.pw-label {
  font-size: 12px;
  color: var(--text-muted);
}

.pw-input {
  padding: 9px 12px;
  background: var(--surface-alt);
  border: 1.5px solid var(--border);
  border-radius: var(--radius-sm);
  color: var(--text);
  font-size: 14px;
  font-family: inherit;
  outline: none;
  transition: border-color var(--transition);
}
.pw-input:focus { border-color: var(--accent); }

.pw-error {
  font-size: 13px;
  color: var(--danger, #dc2626);
}

.pw-success {
  font-size: 13px;
  color: #16a34a;
}

.pw-btn {
  align-self: flex-start;
  padding: 9px 20px;
  background: var(--accent);
  color: #fff;
  border: none;
  border-radius: var(--radius-sm);
  font-size: 13px;
  font-weight: 600;
  font-family: inherit;
  cursor: pointer;
  transition: background var(--transition);
}
.pw-btn:hover:not(:disabled) { background: var(--accent-hover, #6d28d9); }
.pw-btn:disabled { opacity: 0.6; cursor: not-allowed; }

/* ══════════════════════════════════════════════════════════
   МОБАЙЛ (≤ 768px)
══════════════════════════════════════════════════════════ */
@media (max-width: 768px) {
  .profile-content { padding: 16px; max-width: 100%; }

  /* Шапка: меньше паддинг + место под гамбургер */
  .profile-header { padding: 14px 16px 12px 68px; gap: 12px; }
  .profile-title  { font-size: 1rem; }

  /* Карточка профиля: вертикально на маленьком экране */
  .profile-card { flex-direction: column; align-items: center; text-align: center; gap: 12px; padding: 16px; }

  /* Настройки: кнопки темы в столбец на очень маленьком */
  .setting-row { flex-wrap: wrap; gap: 8px; }
  .theme-toggle { width: 100%; gap: 8px; }
  .theme-btn { flex: 1; justify-content: center; }

  /* Секции: меньше паддинг */
  .info-section,
  .settings-section,
  .danger-section { padding: 14px 16px; }
}
</style>