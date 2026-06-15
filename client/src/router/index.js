import { createRouter, createWebHashHistory } from 'vue-router'
import { useSessionStore } from '../stores/session.js'

const routes = [
    {
        path: '/',
        redirect: '/auth',
    },
    {
        path: '/connect',
        name: 'connect',
        component: () => import('../views/ConnectView.vue'),
        meta: { public: true },
    },
    {
        path: '/auth',
        name: 'auth',
        component: () => import('../views/AuthView.vue'),
        meta: { public: true },
    },
    {
        path: '/main',
        name: 'main',
        component: () => import('../views/MainView.vue'),
    },
    {
        path: '/messenger',
        name: 'messenger',
        component: () => import('../views/MessengerView.vue'),
    },
    {
        path: '/mail',
        name: 'mail',
        component: () => import('../views/MailView.vue'),
    },
    {
        path: '/profile',
        name: 'profile',
        component: () => import('../views/ProfileView.vue'),
    },
    {
        path: '/files',
        name: 'files',
        component: () => import('../views/FileView.vue'),
    },
    {
        path: '/boards',
        name: 'boards',
        component: () => import('../views/BoardView.vue'),
    },
    {
        path: '/crm',
        name: 'crm',
        component: () => import('../views/CrmView.vue'),
    },
    {
        path: '/calendar',
        name: 'calendar',
        component: () => import('../views/CalendarView.vue'),
    },
    {
        path: '/telemost',
        name: 'telemost',
        component: () => import('../views/TelemostView.vue'),
    },
    {
        path: '/:pathMatch(.*)*',
        redirect: '/auth',
    },
]

const router = createRouter({
    history: createWebHashHistory(),
    routes,
})

// Глобальный guard
router.beforeEach((to) => {
    // Если сервер не настроен — отправить на /connect (кроме самого /connect)
    const serverConfigured = typeof window !== 'undefined' && !!localStorage.getItem('pulse_server_url')
    if (!serverConfigured && to.name !== 'connect') {
        return { name: 'connect' }
    }

    const session = useSessionStore()
    if (!to.meta.public && !session.isAuthenticated) {
        return { name: 'auth' }
    }
    if (to.name === 'auth' && session.isAuthenticated) {
        return { name: 'main' }
    }
})

export default router