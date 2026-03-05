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

.minimal * {
  transition: none !important;
  animation: none !important;
  box-shadow: none !important;
}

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
}

/* ── Общие стили для скроллбаров ── */
::-webkit-scrollbar { width: 4px; height: 4px; }
::-webkit-scrollbar-track { background: transparent; }
::-webkit-scrollbar-thumb { background: var(--border); border-radius: 4px; }
</style>