<template>
    <div class="sidebar">
        <div class="sidebar-logo" title="Pulse">
            <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"
                stroke-linecap="round" stroke-linejoin="round">
                <polyline points="2,12 6,12 8,4 10,20 12,10 14,14 16,12 22,12" />
            </svg>
        </div>
        <nav class="sidebar-nav">
            <router-link
                v-for="item in navItems"
                :key="item.to"
            :to="item.to"
            class="sidebar-icon"
            :class="{active: $route.name === item.name }"
            :title="item.title"
            >
            {{ item.icon }}
        </router-link>
    </nav>
</div>
</template >

<script setup>
const navItems = [
  { to: '/main',      name: 'main',      icon: '🏠', title: 'Главная'   },
  { to: '/mail',          name: 'mail',      icon: '📧', title: 'Почта'     },
  { to: '/messenger', name: 'messenger', icon: '💬', title: 'Чат'       },
  { to: '#',          name: 'files',     icon: '📁', title: 'Файлы'     },
]
</script>

<style scoped>
.sidebar {
  width: 72px;
  background: var(--sidebar-bg);
  display: flex;
  flex-direction: column;
  align-items: center;
  padding: 16px 0;
  gap: 6px;
  flex-shrink: 0;
}

.sidebar-logo {
  width: 44px;
  height: 44px;
  background: var(--accent);
  border-radius: 12px;
  display: flex;
  align-items: center;
  justify-content: center;
  margin-bottom: 16px;
  box-shadow: 0 4px 12px rgba(2, 132, 199, 0.4);
  flex-shrink: 0;
}

.sidebar-logo svg {
  width: 24px;
  height: 24px;
  color: white;
}

.sidebar-nav {
  display: flex;
  flex-direction: column;
  gap: 4px;
  width: 100%;
  padding: 0 12px;
}

.sidebar-icon {
  width: 100%;
  height: 48px;
  border-radius: 10px;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 20px;
  text-decoration: none;
  transition: background var(--transition);
  color: #94a3b8;
}

.sidebar-icon:hover {
  background: rgba(255, 255, 255, 0.08);
  color: white;
}

.sidebar-icon.active {
  background: var(--sidebar-act);
  color: white;
  box-shadow: 0 4px 12px rgba(2, 132, 199, 0.3);
}
</style>