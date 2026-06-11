<template>
  <router-view />
</template>

<style>
/* ── Глобальные CSS-переменные тем ── */
:root {
  --bg: #f7f6fb;
  --surface: #ffffff;
  --surface-alt: #f0edf8;
  --border: #d8d4e8;
  --text: #1a1826;
  --text-muted: #6e6980;
  --accent: #7c3aed;
  --accent-hover: #6d28d9;
  --accent-glow: rgba(124, 58, 237, 0.12);
  --accent-fg: #ffffff;
  --sidebar-bg: #100d1c;
  --sidebar-act: #7c3aed;
  --chat-bg: #f4f2fa;
  --bubble-out: #7c3aed;
  --bubble-in: #ffffff;
  --bubble-out-fg: #ffffff;
  --bubble-in-fg: #1a1826;
  --danger: #dc2626;
  --shadow: 0 4px 12px rgba(124, 58, 237, 0.08);
  --radius: 12px;
  --radius-sm: 8px;
  --transition: 0.2s;
}

[data-theme="dark"] {
  --bg: #0c0a14;
  --surface: #13101f;
  --surface-alt: #1d1929;
  --border: #2c2838;
  --text: #e8e4f2;
  --text-muted: #7a7590;
  --accent: #a78bfa;
  --accent-hover: #8b5cf6;
  --accent-glow: rgba(167, 139, 250, 0.16);
  --accent-fg: #1a1826;
  --chat-bg: #0a0814;
  --bubble-out: #7c3aed;
  --bubble-in: #1d1929;
  --bubble-out-fg: #f0ecff;
  --bubble-in-fg: #e8e4f2;
  --shadow: 0 4px 16px rgba(0, 0, 0, 0.5);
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