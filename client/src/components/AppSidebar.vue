<template>
    <div class="sidebar" :class="{ collapsed }">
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
                class="sidebar-item"
                :class="{ active: $route.path === item.to }"
                :title="collapsed ? item.title : ''"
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
                <span v-if="!collapsed" class="nav-label">{{ item.title }}</span>
            </router-link>
        </nav>

        <div class="sidebar-bottom">
            <router-link
                to="/profile"
                class="sidebar-item"
                :class="{ active: $route.path === '/profile' }"
                :title="collapsed ? 'Профиль' : ''"
            >
                <svg width="20" height="20" viewBox="0 0 24 24" fill="none"
                     stroke="currentColor" stroke-width="2" stroke-linecap="round">
                    <path d="M20 21v-2a4 4 0 0 0-4-4H8a4 4 0 0 0-4 4v2"/>
                    <circle cx="12" cy="7" r="4"/>
                </svg>
                <span v-if="!collapsed" class="nav-label">Профиль</span>
            </router-link>

            <button class="toggle-btn" @click="toggleSidebar" :title="collapsed ? 'Развернуть' : 'Свернуть'">
                <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                     stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                    <polyline v-if="collapsed" points="9,18 15,12 9,6"/>
                    <polyline v-else points="15,18 9,12 15,6"/>
                </svg>
            </button>
        </div>
    </div>
</template>

<script setup>
import { ref } from 'vue'

const collapsed = ref(localStorage.getItem('sidebarCollapsed') === 'true')

function toggleSidebar() {
    collapsed.value = !collapsed.value
    localStorage.setItem('sidebarCollapsed', String(collapsed.value))
}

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
    width: 220px;
    min-width: 220px;
    background: var(--sidebar-bg);
    display: flex;
    flex-direction: column;
    align-items: stretch;
    padding: 16px 0;
    gap: 4px;
    flex-shrink: 0;
    transition: width 0.2s ease, min-width 0.2s ease;
    overflow: hidden;
}

.sidebar.collapsed {
    width: 72px;
    min-width: 72px;
}

.sidebar-logo {
    width: 44px;
    height: 44px;
    background: var(--accent);
    border-radius: 12px;
    display: flex;
    align-items: center;
    justify-content: center;
    margin: 0 auto 16px;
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
    gap: 2px;
    flex: 1;
    padding: 0 10px;
    overflow: hidden;
}

.sidebar-bottom {
    padding: 0 10px;
    border-top: 1px solid rgba(255, 255, 255, 0.07);
    padding-top: 8px;
    display: flex;
    flex-direction: column;
    gap: 4px;
}

.sidebar-item {
    display: flex;
    align-items: center;
    gap: 12px;
    height: 44px;
    padding: 0 10px;
    border-radius: 10px;
    text-decoration: none;
    color: #94a3b8;
    transition: background var(--transition), color var(--transition);
    white-space: nowrap;
    overflow: hidden;
    flex-shrink: 0;
}

.sidebar.collapsed .sidebar-item {
    justify-content: center;
    padding: 0;
    gap: 0;
}

.sidebar-item:hover {
    background: rgba(255, 255, 255, 0.08);
    color: white;
}

.sidebar-item.active {
    background: var(--sidebar-act);
    color: white;
    box-shadow: 0 4px 12px rgba(2, 132, 199, 0.3);
}

.nav-label {
    font-size: 0.875rem;
    font-weight: 500;
    overflow: hidden;
    text-overflow: ellipsis;
}

.toggle-btn {
    display: flex;
    align-items: center;
    justify-content: center;
    height: 36px;
    width: 100%;
    border: none;
    border-radius: 8px;
    background: transparent;
    color: #94a3b8;
    cursor: pointer;
    transition: background var(--transition), color var(--transition);
}

.toggle-btn:hover {
    background: rgba(255, 255, 255, 0.08);
    color: white;
}
</style>
