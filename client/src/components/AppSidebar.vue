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
                :class="{ active: $route.path === item.to }"
                :title="item.title"
            >
                <svg v-if="item.name === 'main'" width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                    <path d="M3 9l9-7 9 7v11a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>
                    <polyline points="9 22 9 12 15 12 15 22"/>
                </svg>
                <svg v-else-if="item.name === 'mail'" width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M4 4h16c1.1 0 2 .9 2 2v12c0 1.1-.9 2-2 2H4c-1.1 0-2-.9-2-2V6c0-1.1.9-2 2-2z"/>
                    <polyline points="22,6 12,13 2,6"/>
                </svg>
                <svg v-else-if="item.name === 'messenger'" width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z"/>
                </svg>
                <svg v-else-if="item.name === 'boards'" width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <rect x="3" y="3" width="7" height="9" rx="1"/>
                    <rect x="14" y="3" width="7" height="5" rx="1"/>
                    <rect x="14" y="12" width="7" height="9" rx="1"/>
                    <rect x="3" y="16" width="7" height="5" rx="1"/>
                </svg>
                <svg v-else width="20" height="20" viewBox="0 0 24 24"
                     fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/>
                </svg>
            </router-link>
        </nav>

        <!-- Профиль — прибит к низу -->
        <div class="sidebar-bottom">
            <router-link
                to="/profile"
                class="sidebar-icon"
                :class="{ active: $route.path === '/profile' }"
                title="Профиль"
            >
                <svg width="20" height="20" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M20 21v-2a4 4 0 0 0-4-4H8a4 4 0 0 0-4 4v2"/>
                    <circle cx="12" cy="7" r="4"/>
                </svg>
            </router-link>
        </div>
    </div>
</template>

<script setup>
const navItems = [
    { to: '/main',      name: 'main',      title: 'Главная'    },
    { to: '/mail',      name: 'mail',      title: 'Почта'      },
    { to: '/messenger', name: 'messenger', title: 'Мессенджер' },
    { to: '/files',     name: 'files',     title: 'Файлы'      },
    { to: '/boards',    name: 'boards',    title: 'Доски задач' },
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
    flex: 1;
}

.sidebar-bottom {
    width: 100%;
    padding: 0 12px;
    border-top: 1px solid rgba(255, 255, 255, 0.07);
    padding-top: 8px;
}

.sidebar-icon {
    width: 100%;
    height: 48px;
    border-radius: 10px;
    display: flex;
    align-items: center;
    justify-content: center;
    text-decoration: none;
    color: #94a3b8;
    transition: background var(--transition), color var(--transition);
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