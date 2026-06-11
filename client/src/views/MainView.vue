<template>
  <div class="app-layout">
    <AppSidebar />

    <div class="main-content">
      <!-- Шапка -->
      <div class="header">
        <span class="header-title">{{ t('main.title') }}</span>
        <div class="header-right">
          <span class="header-user">{{ session.userName }}</span>
          <router-link to="/profile" class="profile-btn" :title="t('nav.profile')">
            <img
              v-if="session.avatarPath"
              :src="avatarUrl"
              class="profile-btn-img"
              alt=""
            />
            <svg v-else xmlns="http://www.w3.org/2000/svg" width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
              <circle cx="12" cy="8" r="4"/>
              <path d="M4 20c0-4 3.6-7 8-7s8 3 8 7"/>
            </svg>
          </router-link>
        </div>
      </div>

      <!-- Центр -->
      <div class="center-area">
        <div class="welcome-block">
          <!-- Анимированный пульс -->
          <div class="pulse-monitor">
            <svg viewBox="0 0 280 80" preserveAspectRatio="none">
              <line x1="0" y1="40" x2="280" y2="40" stroke="currentColor"
                    stroke-width="1" opacity="0.15" />
              <polyline class="pulse-path"
                points="0,40 50,40 70,40 85,10 100,70 115,5 130,75 145,40 170,40 280,40"
                fill="none" stroke="currentColor" stroke-width="2.5"
                stroke-linecap="round" stroke-linejoin="round" />
            </svg>
          </div>

          <h1 class="pulse-title">Pulse</h1>
          <p class="pulse-subtitle">
            {{ t('main.welcomeDescription') }}
          </p>

          <!-- Быстрый доступ -->
          <div class="quick-links">
            <router-link to="/mail" class="quick-card">
              <span class="qc-icon">
                <svg width="28" height="28" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <path d="M4 4h16c1.1 0 2 .9 2 2v12c0 1.1-.9 2-2 2H4c-1.1 0-2-.9-2-2V6c0-1.1.9-2 2-2z"/>
                  <polyline points="22,6 12,13 2,6"/>
                </svg>
              </span>
              {{ t('nav.mail') }}
            </router-link>
            <router-link to="/messenger" class="quick-card">
              <span class="qc-icon">
                <svg width="28" height="28" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <path d="M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z"/>
                </svg>
              </span>
              {{ t('nav.messenger') }}
            </router-link>
            <router-link to="/telemost" class="quick-card">
              <span class="qc-icon">
                <svg width="28" height="28" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <path d="M23 7l-7 5 7 5V7z"/>
                  <rect x="1" y="5" width="15" height="14" rx="2"/>
                </svg>
              </span>
              {{ t('nav.telemost') }}
            </router-link>
            <router-link to="/files" class="quick-card">
              <span class="qc-icon">
                <svg width="28" height="28" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/>
                </svg>
              </span>
              {{ t('nav.files') }}
            </router-link>
            <router-link to="/boards" class="quick-card">
              <span class="qc-icon">
                <svg width="28" height="28" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <rect x="3" y="3" width="7" height="9" rx="1"/>
                  <rect x="14" y="3" width="7" height="5" rx="1"/>
                  <rect x="14" y="12" width="7" height="9" rx="1"/>
                  <rect x="3" y="16" width="7" height="5" rx="1"/>
                </svg>
              </span>
              {{ t('nav.boards') }}
            </router-link>
            <router-link to="/calendar" class="quick-card">
              <span class="qc-icon">
                <svg width="28" height="28" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <rect x="3" y="4" width="18" height="18" rx="2"/>
                  <line x1="16" y1="2" x2="16" y2="6"/>
                  <line x1="8" y1="2" x2="8" y2="6"/>
                  <line x1="3" y1="10" x2="21" y2="10"/>
                </svg>
              </span>
              {{ t('nav.calendar') }}
            </router-link>
            <router-link to="/profile" class="quick-card">
              <span class="qc-icon">
                <svg width="28" height="28" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <path d="M20 21v-2a4 4 0 0 0-4-4H8a4 4 0 0 0-4 4v2"/>
                  <circle cx="12" cy="7" r="4"/>
                </svg>
              </span>
              {{ t('nav.profile') }}
            </router-link>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { computed } from 'vue'
import { useI18n } from 'vue-i18n'
import AppSidebar from '../components/AppSidebar.vue'
import { useSessionStore } from '../stores/session.js'
import { getApiBase } from '../api.js'

const { t } = useI18n()
const session = useSessionStore()

const avatarUrl = computed(() => {
  if (!session.avatarPath || !session.userId) return ''
  return `${getApiBase()}/files/rawdownload?path=${encodeURIComponent(session.avatarPath)}&user_id=${session.userId}`
})
</script>

<style scoped>
.app-layout {
  height: 100vh;     /* fallback */
  height: 100dvh;    /* iOS Safari: dynamic viewport height (без адресной строки) */
  display: flex;
  overflow: hidden;
}

.main-content {
  flex: 1;
  display: flex;
  flex-direction: column;
  overflow: hidden;
}

/* ── Шапка ── */
.header {
  height: 60px;
  background: var(--surface);
  display: flex;
  align-items: center;
  justify-content: space-between;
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

.header-right {
  display: flex;
  align-items: center;
  gap: 12px;
}

.header-user {
  font-size: 0.875rem;
  color: var(--text-muted);
}

.profile-btn {
  width: 38px;
  height: 38px;
  background: var(--surface-alt);
  border-radius: 50%;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 18px;
  text-decoration: none;
  transition: background var(--transition);
  color: var(--text);
  border: 1.5px solid var(--border);
}

.profile-btn:hover { background: var(--border); }

.profile-btn-img {
  width: 100%;
  height: 100%;
  object-fit: cover;
  border-radius: 50%;
}

/* ── Центральная область ── */
.center-area {
  flex: 1;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 40px;
  overflow: auto;
}

.welcome-block {
  text-align: center;
  max-width: 520px;
}

/* ── Pulse анимация ── */
.pulse-monitor {
  width: 200px;
  height: 80px;
  margin: 0 auto 32px;
  color: var(--accent);
}

.pulse-monitor svg {
  width: 100%;
  height: 100%;
}

@keyframes pulseAnim {
  0%   { stroke-dashoffset: 600; opacity: 0; }
  10%  { opacity: 1; }
  80%  { opacity: 1; }
  100% { stroke-dashoffset: 0; opacity: 0.3; }
}

.pulse-path {
  stroke-dasharray: 600;
  stroke-dashoffset: 600;
  animation: pulseAnim 2.4s ease-in-out infinite;
}

.pulse-title {
  font-size: 2.4rem;
  font-weight: 800;
  color: var(--text);
  margin-bottom: 12px;
  letter-spacing: -0.03em;
}

.pulse-subtitle {
  font-size: 1rem;
  color: var(--text-muted);
  line-height: 1.7;
  margin-bottom: 36px;
}

/* ── Быстрый доступ ── */
.quick-links {
  display: flex;
  gap: 16px;
  justify-content: center;
  flex-wrap: wrap;
}

.quick-card {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 10px;
  padding: 20px 24px;
  background: var(--surface);
  border: 1.5px solid var(--border);
  border-radius: var(--radius);
  text-decoration: none;
  color: var(--text);
  font-size: 0.875rem;
  font-weight: 500;
  transition: border-color var(--transition), box-shadow var(--transition), transform var(--transition);
  min-width: 100px;
}

.qc-icon { font-size: 28px; }

.quick-card:hover {
  border-color: var(--accent);
  box-shadow: 0 4px 16px var(--accent-glow);
  transform: translateY(-2px);
}

/* ══════════════════════════════════════════════════════════
   МОБАЙЛ (≤ 768px)
══════════════════════════════════════════════════════════ */
@media (max-width: 768px) {
  .center-area { padding: 20px 16px; align-items: flex-start; }
  .welcome-block { text-align: center; width: 100%; max-width: 100%; }
  .pulse-title { font-size: 1.8rem; }
  .pulse-subtitle { font-size: 0.875rem; margin-bottom: 24px; }
  .pulse-monitor { width: 150px; height: 60px; margin-bottom: 20px; }

  /* Карточки быстрого доступа: 3 в ряд */
  .quick-links { gap: 10px; }
  .quick-card  { padding: 14px 8px; min-width: calc(33.33% - 7px); flex: 1 1 calc(33.33% - 7px); font-size: 0.75rem; }
  .qc-icon svg { width: 22px; height: 22px; }
}
</style>