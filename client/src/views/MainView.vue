<template>
  <div class="app-layout">
    <AppSidebar />

    <div class="main-content">
      <!-- Шапка -->
      <div class="header">
        <span class="header-title">Главная</span>
        <div class="header-right">
          <span class="header-user">{{ session.userName }}</span>
          <router-link to="/profile" class="profile-btn" title="Профиль">👤</router-link>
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
            Добро пожаловать в корпоративный портал ООО «ТехноСфера».<br>
            Общайтесь, работайте с файлами и оставайтесь на связи с командой.
          </p>

          <!-- Быстрый доступ -->
          <div class="quick-links">
            <router-link to="/messenger" class="quick-card">
              <span class="qc-icon">💬</span>
              Мессенджер
            </router-link>
            <router-link to="/mail" class="quick-card">
              <span class="qc-icon">📧</span>
              Почта
            </router-link>
            <router-link to="/files" class="quick-card">
              <span class="qc-icon">📁</span>
              Файлы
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
              Доски задач
            </router-link>
            <router-link to="/profile" class="quick-card">
              <span class="qc-icon">👤</span>
              Профиль
            </router-link>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import AppSidebar from '../components/AppSidebar.vue'
import { useSessionStore } from '../stores/session.js'

const session = useSessionStore()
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

  /* Карточки быстрого доступа: 2 в ряд */
  .quick-links { gap: 10px; }
  .quick-card  { padding: 14px 12px; min-width: calc(50% - 5px); flex: 1 1 calc(50% - 5px); font-size: 0.8rem; }
  .qc-icon     { font-size: 22px; }
}
</style>