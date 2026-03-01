<template>
  <div class="app-layout">
    <AppSidebar />

    <div class="main-content">
      <!-- Шапка -->
      <div class="header">
        <span class="header-title">Профиль</span>
      </div>

      <!-- Прокручиваемое содержимое -->
      <div class="profile-scroll">
        <div class="profile-card">

          <!-- Аватар + инфо -->
          <div class="profile-hero">
            <div class="avatar">{{ profile.avatar || '👤' }}</div>
            <div class="profile-info">
              <div class="profile-name">{{ profile.fullName || (loading ? 'Загрузка...' : 'Не указано') }}</div>
              <div class="profile-position">{{ profile.position || '—' }}</div>
              <div class="profile-email">{{ profile.email || '—' }}</div>
            </div>
          </div>

          <!-- Доступные папки -->
          <div class="section">
            <div class="section-header">Доступные папки</div>
            <div class="section-body">
              <ul class="folders-list">
                <li v-if="loading" class="loading">Загрузка...</li>
                <li v-else-if="profile.folders.length === 0">Нет доступных папок</li>
                <li v-for="folder in profile.folders" :key="folder">
                  <div class="folder-icon">📁</div>
                  <span>{{ folder }}</span>
                </li>
              </ul>
            </div>
          </div>

          <!-- Настройки -->
          <div class="section">
            <div class="section-header">Настройки интерфейса</div>
            <div class="section-body">

              <!-- Тема -->
              <div class="subsection-label">Тема оформления</div>
              <div class="theme-options">
                <label class="theme-option">
                  <input type="radio" name="theme" value="light"
                         :checked="session.theme === 'light'"
                         @change="session.setTheme('light')" />
                  <div class="theme-swatch swatch-light">☀️</div>
                  <span class="theme-label">Светлая</span>
                </label>
                <label class="theme-option">
                  <input type="radio" name="theme" value="dark"
                         :checked="session.theme === 'dark'"
                         @change="session.setTheme('dark')" />
                  <div class="theme-swatch swatch-dark">🌙</div>
                  <span class="theme-label">Тёмная</span>
                </label>
              </div>

              <hr class="section-divider" />

              <!-- Минималистичный режим -->
              <div class="subsection-label">Производительность</div>
              <div class="toggle-row">
                <label class="switch">
                  <input type="checkbox" :checked="session.minimal"
                         @change="session.setMinimal($event.target.checked)" />
                  <div class="switch-track">
                    <div class="switch-thumb"></div>
                  </div>
                </label>
                <div class="toggle-info">
                  <div class="toggle-label">Минималистичный режим</div>
                  <div class="toggle-desc">Отключает анимации, тени и декоративные элементы</div>
                </div>
              </div>

            </div>
          </div>

        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { reactive, ref, onMounted } from 'vue'
import { useRouter } from 'vue-router'
import AppSidebar from '../components/AppSidebar.vue'
import { useSessionStore } from '../stores/session.js'

const session = useSessionStore()
const router  = useRouter()

const loading = ref(true)
const profile = reactive({
  avatar:   '',
  fullName: '',
  position: '',
  email:    '',
  folders:  [],
})

onMounted(async () => {
  if (!session.userId) {
    router.push({ name: 'auth' })
    return
  }

  try {
    const response = await fetch(
      `http://localhost:50501/api/v1/profile?user_id=${session.userId}`,
      { method: 'GET', headers: { Accept: 'application/json' } }
    )

    if (!response.ok) {
      throw new Error(`HTTP ${response.status}`)
    }

    const data = await response.json()

    profile.avatar   = data.avatar    || '👤'
    profile.fullName = data.full_name  || 'Не указано'
    profile.position = data.position   || '—'
    profile.email    = data.email      || '—'
    profile.folders  = Array.isArray(data.folders_list) ? data.folders_list : []

    if (data.full_name) {
      session.setUserName(data.full_name)
    }
  } catch (err) {
    console.error('Ошибка загрузки профиля:', err)
    profile.fullName = 'Ошибка загрузки'
  } finally {
    loading.value = false
  }
})
</script>

<style scoped>
.app-layout {
  height: 100vh;
  display: flex;
  overflow: hidden;
}

.main-content {
  flex: 1;
  display: flex;
  flex-direction: column;
  overflow: hidden;
}

.header {
  height: 60px;
  background: var(--surface);
  display: flex;
  align-items: center;
  padding: 0 24px;
  border-bottom: 1px solid var(--border);
  flex-shrink: 0;
  transition: background var(--transition), border-color var(--transition);
}

.header-title {
  font-size: 1rem;
  font-weight: 600;
  color: var(--text-muted);
}

.profile-scroll {
  flex: 1;
  overflow-y: auto;
  padding: 32px;
}

.profile-card {
  max-width: 600px;
  margin: 0 auto;
  display: flex;
  flex-direction: column;
  gap: 20px;
}

/* ── Блок аватара ── */
.profile-hero {
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: var(--radius);
  padding: 32px;
  display: flex;
  align-items: center;
  gap: 24px;
  box-shadow: var(--shadow);
  transition: background var(--transition);
}

.avatar {
  width: 88px;
  height: 88px;
  border-radius: 50%;
  background: var(--accent);
  color: var(--accent-fg);
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 36px;
  flex-shrink: 0;
  box-shadow: 0 4px 16px var(--accent-glow);
}

.profile-info { flex: 1; }

.profile-name {
  font-size: 1.4rem;
  font-weight: 700;
  color: var(--text);
  margin-bottom: 4px;
}

.profile-position {
  font-size: 0.9rem;
  color: var(--accent);
  font-weight: 500;
  margin-bottom: 6px;
}

.profile-email { font-size: 0.875rem; color: var(--text-muted); }

/* ── Секция ── */
.section {
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: var(--radius);
  overflow: hidden;
  box-shadow: var(--shadow);
  transition: background var(--transition), border-color var(--transition);
}

.section-header {
  padding: 16px 24px 14px;
  border-bottom: 1px solid var(--border);
  font-size: 0.75rem;
  font-weight: 700;
  text-transform: uppercase;
  letter-spacing: 0.08em;
  color: var(--text-muted);
}

.section-body { padding: 16px 24px; }

/* ── Папки ── */
.folders-list {
  display: flex;
  flex-direction: column;
  gap: 8px;
  list-style: none;
}

.folders-list li {
  display: flex;
  align-items: center;
  gap: 10px;
  padding: 10px 14px;
  background: var(--surface-alt);
  border-radius: var(--radius-sm);
  font-size: 0.875rem;
  color: var(--text);
  border: 1px solid var(--border);
  transition: background var(--transition);
}

.folders-list li:hover { background: var(--border); }

.folder-icon {
  width: 28px;
  height: 28px;
  background: var(--accent-glow);
  border-radius: 6px;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 14px;
  flex-shrink: 0;
}

.folders-list li.loading { color: var(--text-muted); font-style: italic; }

/* ── Тема ── */
.subsection-label {
  font-size: 0.75rem;
  font-weight: 700;
  text-transform: uppercase;
  letter-spacing: 0.07em;
  color: var(--text-muted);
  margin-bottom: 12px;
}

.theme-options { display: flex; gap: 14px; }

.theme-option {
  cursor: pointer;
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 8px;
}

.theme-option input[type="radio"] { display: none; }

.theme-swatch {
  width: 80px;
  height: 56px;
  border-radius: 10px;
  border: 2px solid var(--border);
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 22px;
  cursor: pointer;
  transition: border-color var(--transition), transform var(--transition), box-shadow var(--transition);
}

.swatch-light { background: #f0f4f8; }
.swatch-dark  { background: #0f172a; }

.theme-option input:checked + .theme-swatch {
  border-color: var(--accent);
  box-shadow: 0 0 0 3px var(--accent-glow);
  transform: scale(1.06);
}

.theme-label { font-size: 0.8rem; color: var(--text-muted); }

.section-divider {
  border: none;
  border-top: 1px solid var(--border);
  margin: 16px 0;
}

/* ── Toggle ── */
.toggle-row { display: flex; align-items: center; gap: 14px; }

.switch {
  position: relative;
  width: 44px;
  height: 24px;
  flex-shrink: 0;
}

.switch input { display: none; }

.switch-track {
  position: absolute;
  inset: 0;
  background: var(--border);
  border-radius: 24px;
  cursor: pointer;
  transition: background var(--transition);
}

.switch input:checked ~ .switch-track { background: var(--accent); }

.switch-thumb {
  position: absolute;
  top: 3px;
  left: 3px;
  width: 18px;
  height: 18px;
  background: white;
  border-radius: 50%;
  transition: transform var(--transition);
  pointer-events: none;
}

.switch input:checked ~ .switch-track .switch-thumb {
  transform: translateX(20px);
}

.toggle-info { flex: 1; }

.toggle-label {
  font-size: 0.9rem;
  font-weight: 500;
  color: var(--text);
}

.toggle-desc {
  font-size: 0.8rem;
  color: var(--text-muted);
  margin-top: 2px;
}
</style>