import { createI18n } from 'vue-i18n'
import ru from './locales/ru.js'
import en from './locales/en.js'

const STORAGE_KEY = 'pulse_locale'
const SUPPORTED = ['ru', 'en']
const FALLBACK = 'ru'

function detectInitialLocale() {
    const stored = localStorage.getItem(STORAGE_KEY)
    if (stored && SUPPORTED.includes(stored)) {
        return stored
    }
    const browser = (navigator.language || navigator.userLanguage || '').slice(0, 2).toLowerCase()
    return SUPPORTED.includes(browser) ? browser : FALLBACK
}

export const i18n = createI18n({
    legacy: false,
    locale: detectInitialLocale(),
    fallbackLocale: FALLBACK,
    messages: { ru, en },
})

export function setAppLocale(locale) {
    if (!SUPPORTED.includes(locale)) {
        return
    }
    i18n.global.locale.value = locale
    localStorage.setItem(STORAGE_KEY, locale)
    document.documentElement.setAttribute('lang', locale)
}

export function getAppLocale() {
    return i18n.global.locale.value
}

export const SUPPORTED_LOCALES = SUPPORTED
