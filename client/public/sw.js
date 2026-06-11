const CACHE_NAME = 'pulse-v2';

const SHELL_ASSETS = [
  '/',
  '/index.html',
  '/manifest.json',
  '/icons/icon-192.svg',
  '/icons/icon-512.svg',
];

const OFFLINE_HTML = `<!DOCTYPE html>
<html lang="ru">
<head>
  <meta charset="utf-8"/>
  <meta name="viewport" content="width=device-width,initial-scale=1"/>
  <title>Pulse — нет подключения</title>
  <style>
    body { margin: 0; min-height: 100vh; display: flex; align-items: center;
           justify-content: center; background: #100d1c; color: #e2e8f0;
           font-family: system-ui, sans-serif; text-align: center; padding: 24px; }
    h1 { font-size: 1.4rem; margin-bottom: 12px; color: #a78bfa; }
    p  { color: #94a3b8; font-size: 0.9rem; line-height: 1.6; }
    button { margin-top: 20px; padding: 10px 24px; background: #7c3aed;
             color: white; border: none; border-radius: 8px; font-size: 1rem;
             cursor: pointer; }
    button:hover { background: #6d28d9; }
  </style>
</head>
<body>
  <div>
    <h1>Нет подключения</h1>
    <p>Проверьте соединение с интернетом или доступность сервера Pulse.</p>
    <button onclick="location.reload()">Повторить</button>
  </div>
</body>
</html>`;

self.addEventListener('install', (event) => {
  event.waitUntil(
    caches.open(CACHE_NAME).then((cache) => cache.addAll(SHELL_ASSETS))
  );
  self.skipWaiting();
});

self.addEventListener('activate', (event) => {
  event.waitUntil(
    caches.keys().then((keys) =>
      Promise.all(keys.filter((k) => k !== CACHE_NAME).map((k) => caches.delete(k)))
    )
  );
  self.clients.claim();
});

self.addEventListener('fetch', (event) => {
  if (event.request.method !== 'GET') return;

  // API запросы — только сеть, без кеша
  if (event.request.url.includes('/api/')) return;

  event.respondWith(
    fetch(event.request)
      .then((response) => {
        // Обновляем кеш при успешном ответе
        const clone = response.clone();
        caches.open(CACHE_NAME).then((cache) => cache.put(event.request, clone));
        return response;
      })
      .catch(() =>
        caches.match(event.request).then(
          (cached) => cached || new Response(OFFLINE_HTML, {
            headers: { 'Content-Type': 'text/html; charset=utf-8' },
          })
        )
      )
  );
});

// Уведомить все вкладки о новой версии SW
self.addEventListener('message', (event) => {
  if (event.data === 'skipWaiting') {
    self.skipWaiting();
  }
});
