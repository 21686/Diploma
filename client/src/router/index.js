import { createRouter, createWebHashHistory } from 'vue-router'
import { useSessionStore } from '../stores/session.js'
import MailView from '../views/MailView.vue'


const routes = [
    {
        path: '/',
        redirect: '/auth',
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
        path: '/profile',
        name: 'profile',
        component: () => import('../views/ProfileView.vue'),
    },
    {
        path: '/:pathMatch(.*)*',
        redirect: '/auth',
    },
    { path: '/mail', component: MailView, meta: { requiresAuth: true } },
]

const router = createRouter({
    history: createWebHashHistory(),
    routes,
})

// Глобальный guard — редирект на /auth если не авторизован
router.beforeEach((to) => {
    const session = useSessionStore()
    if (!to.meta.public && !session.isAuthenticated) {
        return { name: 'auth' }
    }
    if (to.name === 'auth' && session.isAuthenticated) {
        return { name: 'main' }
    }
})

export default router