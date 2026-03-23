<template>
  <router-view />
</template>

<style>
/* ── Глобальные CSS-переменные тем ── */
:root {
  --bg: #f0f4f8;
  --surface: #ffffff;
  --surface-alt: #e8f1f8;
  --border: #c3d9ed;
  --text: #0f1f2e;
  --text-muted: #5a7a96;
  --accent: #0284c7;
  --accent-hover: #0369a1;
  --accent-glow: rgba(2, 132, 199, 0.18);
  --accent-fg: #ffffff;
  --sidebar-bg: #0f172a;
  --sidebar-act: #0284c7;
  --chat-bg: #f5f9fd;
  --bubble-out: #0284c7;
  --bubble-in: #ffffff;
  --bubble-out-fg: #ffffff;
  --bubble-in-fg: #0f1f2e;
  --danger: #dc2626;
  --shadow: 0 4px 12px rgba(2, 132, 199, 0.1);
  --radius: 12px;
  --radius-sm: 8px;
  --transition: 0.2s;
}

[data-theme="dark"] {
  --bg: #070d1a;
  --surface: #0f172a;
  --surface-alt: #1e293b;
  --border: #1e3a5f;
  --text: #dce8f5;
  --text-muted: #6b8fb5;
  --accent: #38bdf8;
  --accent-hover: #0ea5e9;
  --accent-glow: rgba(56, 189, 248, 0.18);
  --accent-fg: #0f172a;
  --chat-bg: #080e1c;
  --bubble-out: #0369a1;
  --bubble-in: #1e293b;
  --bubble-out-fg: #e2f0fb;
  --bubble-in-fg: #dce8f5;
  --shadow: 0 4px 16px rgba(0, 0, 0, 0.45);
}

/* ── Минималистичный режим ── */
.minimal {
  --shadow: none;
  --radius: 4px;
  --radius-sm: 2px;
  --accent-glow: transparent;
  --transition: 0s;
}

.minimal *,
.minimal *::before,
.minimal *::after {
  transition: none !important;
  animation: none !important;
  box-shadow: none !important;
  text-shadow: none !important;
  backdrop-filter: none !important;
  -webkit-backdrop-filter: none !important;
  background-image: none !important;
}

/* Скрыть чисто декоративные элементы */
.minimal .pulse-monitor { display: none !important; }
.minimal .auth-decor    { display: none !important; }

/* ── Reset ── */
*, *::before, *::after {
  margin: 0;
  padding: 0;
  box-sizing: border-box;
}

body {
  font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Arial, sans-serif;
  background: var(--bg);
  color: var(--text);
  transition: background var(--transition), color var(--transition);
  /* Отключаем bounce-scroll на iOS (фон не «просвечивает» за края) */
  overscroll-behavior: none;
}

/* ── Общие стили для скроллбаров ── */
::-webkit-scrollbar { width: 4px; height: 4px; }
::-webkit-scrollbar-track { background: transparent; }
::-webkit-scrollbar-thumb { background: var(--border); border-radius: 4px; }

/* ══════════════════════════════════════════════════════════════════════════════
   МОБАЙЛ (≤ 768px) — глобальные правки
══════════════════════════════════════════════════════════════════════════════ */
@media (max-width: 768px) {
  /* Убираем голубую подсветку тапа на iOS/Android */
  * {
    -webkit-tap-highlight-color: transparent;
  }

  /* font-size ≥ 16px — предотвращает авто-зум на iOS при фокусе на input */
  input, textarea, select {
    font-size: 16px !important;
  }

  /* ── Высота на всю область видимости ──
     100vh на iOS Safari НЕ учитывает адресную строку.
     100dvh (dynamic viewport height) — правильное значение.
     Fallback: 100vh для браузеров без поддержки dvh. */
  .app-layout,
  .page-layout,
  .layout {
    height: 100vh;            /* fallback */
    height: 100dvh;           /* современные браузеры + iOS 15.4+ */
    flex-direction: row;
  }

  /* ── Единый мобильный хедер (все вью) ──
     Отступ слева под гамбургер-кнопку */
  .header,
  .chat-header,
  .chat-list-header,
  .cal-header,
  .kanban-header,
  .board-menu-header,
  .profile-header,
  .breadcrumb-bar,
  .mail-list-header,
  .tm-panel-header,
  .tm-main-header {
    padding-left: 68px !important;
  }
}

/* ── iPhone safe-area (notch / Dynamic Island / домашняя полоска) ──
   Применяется всегда когда viewport-fit=cover */
@supports (padding: env(safe-area-inset-top)) {
  /* Гамбургер-кнопка: не перекрывается чёлкой */
  .mobile-menu-btn {
    top: max(14px, env(safe-area-inset-top));
    left: max(14px, env(safe-area-inset-left));
  }

  /* Нижние элементы ввода: над домашней полоской */
  .chat-input-area {
    padding-bottom: max(14px, calc(env(safe-area-inset-bottom) + 6px));
  }

  /* Сайдбар: полная высота с учётом выреза */
  .sidebar {
    padding-top: max(16px, env(safe-area-inset-top));
    padding-bottom: max(16px, env(safe-area-inset-bottom));
  }

  /* Хедеры: отступ от вырезки сверху */
  @media (max-width: 768px) {
    .header,
    .chat-header,
    .chat-list-header,
    .cal-header,
    .kanban-header,
    .board-menu-header,
    .profile-header,
    .breadcrumb-bar,
    .mail-list-header,
    .tm-panel-header,
    .tm-main-header {
      padding-top: max(12px, calc(env(safe-area-inset-top) + 4px)) !important;
    }

    /* Гамбургер под safe-area */
    .mobile-menu-btn {
      top: max(14px, env(safe-area-inset-top));
    }
  }
}
</style>