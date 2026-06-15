<template>
    <div class="layout">
        <AppSidebar />

        <div class="crm-root">
            <div class="crm-header">
                <h2 class="crm-title">{{ t('crm.title') }}</h2>
                <span v-if="provider" class="crm-provider">{{ providerLabel }}</span>
                <span v-if="provider === 'demo'" class="crm-demo-badge">{{ t('crm.demoMode') }}</span>
                <div class="crm-header-spacer"></div>
                <button class="btn-outline" :disabled="loading" @click="loadAll">
                    {{ loading ? t('crm.loading') : t('crm.refresh') }}
                </button>
            </div>

            <!-- Ошибка / не настроено -->
            <div v-if="error" class="crm-state crm-error">{{ error }}</div>

            <div v-else class="crm-body">
                <!-- Сводка -->
                <div class="crm-cards">
                    <div class="crm-card">
                        <div class="crm-card-label">{{ t('crm.totalDeals') }}</div>
                        <div class="crm-card-value">{{ summary.total_deals ?? '—' }}</div>
                    </div>
                    <div class="crm-card">
                        <div class="crm-card-label">{{ t('crm.totalAmount') }}</div>
                        <div class="crm-card-value">{{ formatMoney(summary.total_amount) }}</div>
                    </div>
                    <div class="crm-card">
                        <div class="crm-card-label">{{ t('crm.totalContacts') }}</div>
                        <div class="crm-card-value">{{ contacts.length || '—' }}</div>
                    </div>
                </div>

                <!-- Воронка сделок -->
                <section class="crm-section">
                    <h3 class="crm-section-title">{{ t('crm.pipeline') }}</h3>
                    <div v-if="!deals.length && !loading" class="crm-state">{{ t('crm.noDeals') }}</div>
                    <div v-else class="crm-pipeline">
                        <div v-for="stage in stages" :key="stage.stage" class="crm-stage">
                            <div class="crm-stage-head">
                                <span class="crm-stage-name">{{ stage.stage_name }}</span>
                                <span class="crm-stage-count">{{ stage.count }}</span>
                            </div>
                            <div class="crm-stage-sum">{{ formatMoney(stage.amount) }}</div>
                            <div class="crm-stage-cards">
                                <div v-for="d in dealsByStage(stage.stage)" :key="d.id" class="crm-deal">
                                    <div class="crm-deal-title">{{ d.title }}</div>
                                    <div class="crm-deal-meta">
                                        <span class="crm-deal-amount">{{ formatMoney(d.amount, d.currency) }}</span>
                                        <span v-if="d.contact_name" class="crm-deal-contact">{{ d.contact_name }}</span>
                                    </div>
                                </div>
                            </div>
                        </div>
                    </div>
                </section>

                <!-- Контакты -->
                <section class="crm-section">
                    <h3 class="crm-section-title">{{ t('crm.contacts') }}</h3>
                    <div v-if="!contacts.length && !loading" class="crm-state">{{ t('crm.noContacts') }}</div>
                    <table v-else class="crm-table">
                        <thead>
                            <tr>
                                <th>{{ t('crm.name') }}</th>
                                <th>{{ t('crm.company') }}</th>
                                <th>{{ t('crm.email') }}</th>
                                <th>{{ t('crm.phone') }}</th>
                            </tr>
                        </thead>
                        <tbody>
                            <tr v-for="c in contacts" :key="c.id">
                                <td>{{ c.name }}</td>
                                <td>{{ c.company || '—' }}</td>
                                <td>{{ c.email || '—' }}</td>
                                <td>{{ c.phone || '—' }}</td>
                            </tr>
                        </tbody>
                    </table>
                </section>
            </div>
        </div>
    </div>
</template>

<script setup>
import { ref, computed, onMounted } from 'vue'
import { useI18n } from 'vue-i18n'
import AppSidebar from '@/components/AppSidebar.vue'
import { getApiBase, apiFetch } from '@/api.js'

const { t, locale } = useI18n()

const loading  = ref(false)
const error    = ref('')
const provider = ref('')
const deals    = ref([])
const contacts = ref([])
const summary  = ref({ total_deals: 0, total_amount: 0, by_stage: [] })

const providerLabel = computed(() => {
    if (provider.value === 'bitrix24') return 'Bitrix24'
    if (provider.value === 'amocrm') return 'amoCRM'
    if (provider.value === 'demo') return 'Demo'
    return provider.value
})

// Этапы воронки в порядке появления в сводке (сохраняем порядок CRM)
const stages = computed(() => summary.value.by_stage || [])

function dealsByStage(stage) {
    return deals.value.filter(d => d.stage === stage)
}

function formatMoney(amount, currency = 'RUB') {
    if (amount === null || amount === undefined) return '—'
    const tag = locale.value === 'en' ? 'en-US' : 'ru-RU'
    try {
        return new Intl.NumberFormat(tag, {
            style: 'currency', currency: currency || 'RUB', maximumFractionDigits: 0,
        }).format(amount)
    } catch {
        return `${amount} ${currency}`
    }
}

async function loadAll() {
    loading.value = true
    error.value = ''
    try {
        const [sRes, dRes, cRes] = await Promise.all([
            apiFetch(`${getApiBase()}/crm/summary`),
            apiFetch(`${getApiBase()}/crm/deals`),
            apiFetch(`${getApiBase()}/crm/contacts`),
        ])
        const s = await sRes.json()
        const d = await dRes.json()
        const c = await cRes.json()
        if (!sRes.ok || s.ok === false) {
            error.value = s.error === 'unauthorized'
                ? t('crm.authError')
                : (s.error || t('crm.loadError'))
            return
        }
        provider.value = s.provider || d.provider || ''
        summary.value  = s
        deals.value    = d.deals || []
        contacts.value = c.contacts || []
    } catch {
        error.value = t('crm.unavailable')
    } finally {
        loading.value = false
    }
}

onMounted(loadAll)
</script>

<style scoped>
.layout {
    display: flex;
    height: 100vh;
    height: 100dvh;
    overflow: hidden;
    background: var(--bg, #1a1b2e);
}

.crm-root {
    flex: 1;
    display: flex;
    flex-direction: column;
    overflow: hidden;
    color: var(--text, #cdd6f4);
}

.crm-header {
    display: flex;
    align-items: center;
    gap: 12px;
    padding: 16px 24px;
    border-bottom: 1px solid var(--border, #2a2a3d);
    flex-shrink: 0;
}

.crm-title { font-size: 1.1rem; font-weight: 600; margin: 0; }
.crm-header-spacer { flex: 1; }

.crm-provider {
    font-size: 0.78rem;
    color: var(--text-muted, #888);
    border: 1px solid var(--border, #2a2a3d);
    padding: 2px 8px;
    border-radius: 99px;
}

.crm-demo-badge {
    font-size: 0.72rem;
    color: var(--accent, #7c3aed);
    background: rgba(124, 58, 237, 0.14);
    padding: 2px 8px;
    border-radius: 99px;
}

.crm-body {
    flex: 1;
    overflow-y: auto;
    padding: 20px 24px;
    display: flex;
    flex-direction: column;
    gap: 24px;
}

.crm-state {
    padding: 24px;
    text-align: center;
    color: var(--text-muted, #888);
    font-size: 0.9rem;
}
.crm-error { color: #ef4444; }

/* Сводка */
.crm-cards {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(180px, 1fr));
    gap: 16px;
}
.crm-card {
    background: var(--surface, #1e1f33);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 12px;
    padding: 18px 20px;
}
.crm-card-label { font-size: 0.8rem; color: var(--text-muted, #888); margin-bottom: 8px; }
.crm-card-value { font-size: 1.5rem; font-weight: 700; }

/* Воронка */
.crm-section-title { font-size: 0.95rem; font-weight: 600; margin: 0 0 12px; }
.crm-pipeline {
    display: flex;
    gap: 14px;
    overflow-x: auto;
    align-items: flex-start;
    padding-bottom: 6px;
}
.crm-stage {
    background: var(--surface, #1e1f33);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 12px;
    width: 250px;
    flex-shrink: 0;
    padding: 12px;
}
.crm-stage-head {
    display: flex;
    align-items: center;
    justify-content: space-between;
    margin-bottom: 4px;
}
.crm-stage-name { font-size: 0.85rem; font-weight: 600; }
.crm-stage-count {
    font-size: 0.72rem;
    background: rgba(124, 58, 237, 0.18);
    color: var(--accent, #7c3aed);
    border-radius: 99px;
    padding: 1px 8px;
}
.crm-stage-sum { font-size: 0.78rem; color: var(--text-muted, #888); margin-bottom: 10px; }
.crm-stage-cards { display: flex; flex-direction: column; gap: 8px; }

.crm-deal {
    background: var(--bg, #14152a);
    border: 1px solid var(--border, #2a2a3d);
    border-left: 3px solid var(--accent, #7c3aed);
    border-radius: 8px;
    padding: 10px;
}
.crm-deal-title { font-size: 0.85rem; font-weight: 500; margin-bottom: 6px; }
.crm-deal-meta {
    display: flex;
    flex-wrap: wrap;
    gap: 8px;
    font-size: 0.75rem;
    color: var(--text-muted, #888);
}
.crm-deal-amount { color: var(--text, #cdd6f4); font-weight: 600; }

/* Контакты */
.crm-table {
    width: 100%;
    border-collapse: collapse;
    background: var(--surface, #1e1f33);
    border: 1px solid var(--border, #2a2a3d);
    border-radius: 12px;
    overflow: hidden;
}
.crm-table th,
.crm-table td {
    text-align: left;
    padding: 10px 14px;
    font-size: 0.85rem;
    border-bottom: 1px solid var(--border, #2a2a3d);
}
.crm-table th { color: var(--text-muted, #888); font-weight: 600; }
.crm-table tbody tr:last-child td { border-bottom: none; }

.btn-outline {
    background: transparent;
    border: 1px solid var(--border, #2a2a3d);
    color: var(--text, #cdd6f4);
    padding: 7px 14px;
    border-radius: 8px;
    font-size: 0.85rem;
    cursor: pointer;
}
.btn-outline:hover:not(:disabled) { border-color: var(--accent, #7c3aed); }
.btn-outline:disabled { opacity: 0.6; cursor: default; }
</style>
