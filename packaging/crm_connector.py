#!/usr/bin/env python3
"""
Pulse CRM connector — read-only прокси к внешней CRM.

Отдаёт нормализованные данные CRM (сделки, контакты, сводка) фронтенду Pulse
по адресу /api/v1/crm/* (nginx проксирует на этот сервис). C++-ядро не трогаем.

Особенности:
  • только stdlib (как setup.py), без pip-зависимостей;
  • токены/секреты CRM живут здесь, в crm_config.json — фронт их не видит;
  • запросы защищены пользовательской сессией Pulse (таблица sessions);
  • провайдер подключается адаптером: demo (по умолчанию) | bitrix24;
  • короткий кэш ответов, чтобы не упираться в rate limit CRM.

Запуск:  PULSE_CRM_BIND=127.0.0.1 python3 crm_connector.py
"""
from __future__ import annotations

import http.server
import json
import os
import subprocess
import threading
import time
import urllib.request
import urllib.parse
from pathlib import Path

# ── Константы ───────────────────────────────────────────────────────────────────

CRM_PORT      = int(os.environ.get("PULSE_CRM_PORT", "50510"))
INSTALL_DIR   = Path(os.environ.get("PULSE_INSTALL_DIR", str(Path(__file__).parent.resolve())))
CONFIG_FILE   = INSTALL_DIR / "crm_config.json"
DB_CONFIG     = INSTALL_DIR / "db_config.json"
POSTGRES_CONTAINER = "pulse_postgres"

_TOKEN_CHARS = set(
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")

# Кэш: { resource: (expires_epoch, data) }
_cache: dict = {}
_cache_lock = threading.Lock()


# ── Конфиг ──────────────────────────────────────────────────────────────────────

def _load_config() -> dict:
    try:
        if CONFIG_FILE.exists():
            return json.loads(CONFIG_FILE.read_text(encoding="utf-8"))
    except Exception:
        pass
    return {"provider": "demo", "cache_ttl": 30,
            "bitrix24": {"webhook_url": ""},
            "amocrm": {"subdomain": "", "access_token": "", "currency": "RUB"}}


# ── Аутентификация (пользовательская сессия Pulse) ──────────────────────────────

def _extract_token(handler) -> str:
    auth = handler.headers.get("Authorization", "") or ""
    if auth.startswith("Bearer "):
        return auth[7:].strip()
    hdr = (handler.headers.get("X-Auth-Token", "") or "").strip()
    if hdr:
        return hdr
    try:
        q = urllib.parse.parse_qs(urllib.parse.urlparse(handler.path).query)
        return (q.get("token", [""])[0] or "").strip()
    except Exception:
        return ""


def _valid_session(handler) -> bool:
    token = _extract_token(handler)
    if not token or len(token) > 256 or any(c not in _TOKEN_CHARS for c in token):
        return False
    try:
        db = json.loads(DB_CONFIG.read_text())
    except Exception:
        return False
    user = db.get("user", "pulse")
    name = db.get("dbname", "corporate_system")
    query = ("SELECT 1 FROM sessions "
             f"WHERE token = '{token}' AND expires_at > CURRENT_TIMESTAMP LIMIT 1")
    try:
        r = subprocess.run(
            ["docker", "exec", POSTGRES_CONTAINER,
             "psql", "-U", user, "-d", name, "-tAX", "-c", query],
            capture_output=True, timeout=10,
        )
        return r.returncode == 0 and r.stdout.decode("utf-8", "replace").strip() == "1"
    except Exception:
        return False


# ── Кэш ──────────────────────────────────────────────────────────────────────────

def _cached(resource: str, ttl: int, producer):
    now = time.time()
    with _cache_lock:
        hit = _cache.get(resource)
        if hit and hit[0] > now:
            return hit[1]
    data = producer()
    with _cache_lock:
        _cache[resource] = (now + max(ttl, 1), data)
    return data


# ── Провайдер: DEMO ─────────────────────────────────────────────────────────────

_DEMO_STAGES = [
    ("new",        "Новая заявка"),
    ("negotiation", "Переговоры"),
    ("proposal",   "Коммерческое предложение"),
    ("won",        "Сделка закрыта"),
]

_DEMO_DEALS = [
    {"id": 1, "title": "Поставка серверов «Орион»",      "amount": 1250000, "stage": "negotiation", "contact_name": "ООО «Орион»",       "responsible": "Иванов И.",  "created_at": 1781200000},
    {"id": 2, "title": "Внедрение Pulse в «ТехноСвет»",   "amount": 480000,  "stage": "proposal",    "contact_name": "ТехноСвет",          "responsible": "Петрова А.", "created_at": 1781000000},
    {"id": 3, "title": "Лицензии на 50 рабочих мест",     "amount": 300000,  "stage": "won",         "contact_name": "АО «Вектор»",        "responsible": "Иванов И.",  "created_at": 1780500000},
    {"id": 4, "title": "Пилот для «СтройГрупп»",          "amount": 90000,   "stage": "new",         "contact_name": "СтройГрупп",         "responsible": "Сидоров К.", "created_at": 1781300000},
    {"id": 5, "title": "Продление поддержки «Меридиан»",  "amount": 210000,  "stage": "negotiation", "contact_name": "Меридиан",           "responsible": "Петрова А.", "created_at": 1781250000},
    {"id": 6, "title": "Интеграция телефонии",            "amount": 160000,  "stage": "proposal",    "contact_name": "ООО «Связь+»",       "responsible": "Сидоров К.", "created_at": 1781100000},
]

_DEMO_CONTACTS = [
    {"id": 1, "name": "Алексей Орлов",   "company": "ООО «Орион»",  "email": "orlov@orion.ru",    "phone": "+7 900 111-22-33", "created_at": 1780900000},
    {"id": 2, "name": "Марина Светлова", "company": "ТехноСвет",    "email": "m.s@technosvet.ru", "phone": "+7 901 222-33-44", "created_at": 1780800000},
    {"id": 3, "name": "Дмитрий Векторов", "company": "АО «Вектор»", "email": "d.v@vektor.ru",     "phone": "+7 902 333-44-55", "created_at": 1780700000},
    {"id": 4, "name": "Ольга Строева",   "company": "СтройГрупп",   "email": "stroeva@sg.ru",     "phone": "+7 903 444-55-66", "created_at": 1780600000},
]


def _demo_deals():
    names = dict(_DEMO_STAGES)
    return [{**d, "currency": "RUB", "stage_name": names.get(d["stage"], d["stage"])}
            for d in _DEMO_DEALS]


def _demo_contacts():
    return list(_DEMO_CONTACTS)


# ── Провайдер: Bitrix24 (inbound webhook, без OAuth) ────────────────────────────

def _b24_call(webhook_url: str, method: str, params: dict) -> dict:
    base = webhook_url.rstrip("/")
    url = f"{base}/{method}.json"
    data = urllib.parse.urlencode(params, doseq=True).encode("utf-8")
    req = urllib.request.Request(url, data=data, method="POST")
    with urllib.request.urlopen(req, timeout=15) as resp:
        return json.loads(resp.read().decode("utf-8"))


def _b24_stage_names(webhook_url: str) -> dict:
    try:
        res = _b24_call(webhook_url, "crm.status.list",
                        {"filter[ENTITY_ID]": "DEAL_STAGE"})
        return {s.get("STATUS_ID"): s.get("NAME") for s in res.get("result", [])}
    except Exception:
        return {}


def _b24_deals(webhook_url: str) -> list:
    stages = _b24_stage_names(webhook_url)
    res = _b24_call(webhook_url, "crm.deal.list", {
        "select[]": ["ID", "TITLE", "OPPORTUNITY", "CURRENCY_ID", "STAGE_ID", "DATE_CREATE", "ASSIGNED_BY_ID"],
        "order[DATE_CREATE]": "DESC",
        "start": 0,
    })
    out = []
    for d in res.get("result", []):
        created = 0
        try:
            # Bitrix отдаёт ISO-8601; берём только дату для простоты
            created = int(time.mktime(time.strptime(d.get("DATE_CREATE", "")[:19], "%Y-%m-%dT%H:%M:%S")))
        except Exception:
            created = 0
        out.append({
            "id": int(d.get("ID", 0)),
            "title": d.get("TITLE", ""),
            "amount": float(d.get("OPPORTUNITY", 0) or 0),
            "currency": d.get("CURRENCY_ID", "RUB"),
            "stage": d.get("STAGE_ID", ""),
            "stage_name": stages.get(d.get("STAGE_ID", ""), d.get("STAGE_ID", "")),
            "contact_name": "",
            "responsible": str(d.get("ASSIGNED_BY_ID", "")),
            "created_at": created,
        })
    return out


def _b24_contacts(webhook_url: str) -> list:
    res = _b24_call(webhook_url, "crm.contact.list", {
        "select[]": ["ID", "NAME", "LAST_NAME", "COMPANY_TITLE", "EMAIL", "PHONE", "DATE_CREATE"],
        "order[DATE_CREATE]": "DESC",
    })
    out = []
    for c in res.get("result", []):
        email = ""
        if isinstance(c.get("EMAIL"), list) and c["EMAIL"]:
            email = c["EMAIL"][0].get("VALUE", "")
        phone = ""
        if isinstance(c.get("PHONE"), list) and c["PHONE"]:
            phone = c["PHONE"][0].get("VALUE", "")
        name = " ".join(x for x in [c.get("NAME", ""), c.get("LAST_NAME", "")] if x).strip()
        out.append({
            "id": int(c.get("ID", 0)),
            "name": name or f"#{c.get('ID')}",
            "company": c.get("COMPANY_TITLE", ""),
            "email": email,
            "phone": phone,
            "created_at": 0,
        })
    return out


# ── Провайдер: amoCRM (долгоживущий токен приватной интеграции, API v4) ──────────

def _amo_get(subdomain: str, token: str, path: str, params: dict | None = None) -> dict:
    base = f"https://{subdomain}.amocrm.ru"
    qs = ("?" + urllib.parse.urlencode(params)) if params else ""
    req = urllib.request.Request(base + path + qs, method="GET")
    req.add_header("Authorization", f"Bearer {token}")
    req.add_header("Content-Type", "application/json")
    with urllib.request.urlopen(req, timeout=15) as r:
        raw = r.read().decode("utf-8")
    if not raw.strip():           # amoCRM отдаёт 204 без тела, если сущностей нет
        return {}
    return json.loads(raw)


def _amo_status_names(subdomain: str, token: str) -> dict:
    try:
        data = _amo_get(subdomain, token, "/api/v4/leads/pipelines")
        names = {}
        for p in data.get("_embedded", {}).get("pipelines", []):
            for s in p.get("_embedded", {}).get("statuses", []):
                names[s.get("id")] = s.get("name")
        return names
    except Exception:
        return {}


def _amo_deals(cfg: dict) -> list:
    a = cfg.get("amocrm", {})
    sub = (a.get("subdomain") or "").strip()
    tok = (a.get("access_token") or "").strip()
    names = _amo_status_names(sub, tok)
    data = _amo_get(sub, tok, "/api/v4/leads", {"limit": 50})
    out = []
    for l in data.get("_embedded", {}).get("leads", []):
        sid = l.get("status_id")
        out.append({
            "id": l.get("id"),
            "title": l.get("name") or f"#{l.get('id')}",
            "amount": float(l.get("price") or 0),
            "currency": a.get("currency", "RUB"),
            "stage": str(sid),
            "stage_name": names.get(sid, str(sid)),
            "contact_name": "",
            "responsible": str(l.get("responsible_user_id", "")),
            "created_at": int(l.get("created_at") or 0),
        })
    return out


def _amo_contacts(cfg: dict) -> list:
    a = cfg.get("amocrm", {})
    sub = (a.get("subdomain") or "").strip()
    tok = (a.get("access_token") or "").strip()
    data = _amo_get(sub, tok, "/api/v4/contacts", {"limit": 50})
    out = []
    for c in data.get("_embedded", {}).get("contacts", []):
        email, phone = "", ""
        for f in (c.get("custom_fields_values") or []):
            code = f.get("field_code")
            vals = f.get("values") or []
            if code == "EMAIL" and vals:
                email = vals[0].get("value", "")
            elif code == "PHONE" and vals:
                phone = vals[0].get("value", "")
        out.append({
            "id": c.get("id"),
            "name": c.get("name") or f"#{c.get('id')}",
            "company": "",
            "email": email,
            "phone": phone,
            "created_at": int(c.get("created_at") or 0),
        })
    return out


# ── Унифицированная выдача провайдера ───────────────────────────────────────────

def _provider_deals(cfg: dict) -> list:
    prov = cfg.get("provider", "demo")
    if prov == "bitrix24":
        return _b24_deals(cfg.get("bitrix24", {}).get("webhook_url", ""))
    if prov == "amocrm":
        return _amo_deals(cfg)
    return _demo_deals()


def _provider_contacts(cfg: dict) -> list:
    prov = cfg.get("provider", "demo")
    if prov == "bitrix24":
        return _b24_contacts(cfg.get("bitrix24", {}).get("webhook_url", ""))
    if prov == "amocrm":
        return _amo_contacts(cfg)
    return _demo_contacts()


def _summary(deals: list) -> dict:
    by_stage: dict = {}
    total_amount = 0.0
    for d in deals:
        total_amount += float(d.get("amount", 0) or 0)
        key = d.get("stage", "")
        st = by_stage.setdefault(key, {"stage": key, "stage_name": d.get("stage_name", key),
                                       "count": 0, "amount": 0.0})
        st["count"] += 1
        st["amount"] += float(d.get("amount", 0) or 0)
    return {
        "total_deals": len(deals),
        "total_amount": round(total_amount, 2),
        "by_stage": list(by_stage.values()),
    }


# ── HTTP ─────────────────────────────────────────────────────────────────────────

def _send_json(handler, data, status=200):
    body = json.dumps(data, ensure_ascii=False).encode("utf-8")
    handler.send_response(status)
    handler.send_header("Content-Type", "application/json; charset=utf-8")
    handler.send_header("Content-Length", str(len(body)))
    handler.end_headers()
    handler.wfile.write(body)


class CrmHandler(http.server.BaseHTTPRequestHandler):

    def log_message(self, *a):  # тихо
        pass

    def _path(self) -> str:
        return self.path.split("?")[0].rstrip("/")

    def do_GET(self):
        path = self._path()
        cfg = _load_config()
        ttl = int(cfg.get("cache_ttl", 30))
        provider = cfg.get("provider", "demo")

        # /status — лёгкая проверка доступности (без чувствительных данных),
        # тоже под сессией: CRM-данные видят только вошедшие пользователи.
        if path.endswith("/crm/status"):
            if not _valid_session(self):
                _send_json(self, {"ok": False, "error": "unauthorized"}, 401)
                return
            if provider == "bitrix24":
                configured = bool(cfg.get("bitrix24", {}).get("webhook_url"))
            elif provider == "amocrm":
                amo = cfg.get("amocrm", {})
                configured = bool(amo.get("subdomain") and amo.get("access_token"))
            else:
                configured = True
            _send_json(self, {"ok": True, "provider": provider, "configured": configured})
            return

        if path.endswith("/crm/deals"):
            if not _valid_session(self):
                _send_json(self, {"ok": False, "error": "unauthorized"}, 401)
                return
            try:
                deals = _cached(f"deals:{provider}", ttl, lambda: _provider_deals(cfg))
                _send_json(self, {"ok": True, "provider": provider, "deals": deals})
            except Exception as e:
                _send_json(self, {"ok": False, "error": f"CRM недоступна: {e}"}, 502)
            return

        if path.endswith("/crm/contacts"):
            if not _valid_session(self):
                _send_json(self, {"ok": False, "error": "unauthorized"}, 401)
                return
            try:
                contacts = _cached(f"contacts:{provider}", ttl, lambda: _provider_contacts(cfg))
                _send_json(self, {"ok": True, "provider": provider, "contacts": contacts})
            except Exception as e:
                _send_json(self, {"ok": False, "error": f"CRM недоступна: {e}"}, 502)
            return

        if path.endswith("/crm/summary"):
            if not _valid_session(self):
                _send_json(self, {"ok": False, "error": "unauthorized"}, 401)
                return
            try:
                deals = _cached(f"deals:{provider}", ttl, lambda: _provider_deals(cfg))
                _send_json(self, {"ok": True, "provider": provider, **_summary(deals)})
            except Exception as e:
                _send_json(self, {"ok": False, "error": f"CRM недоступна: {e}"}, 502)
            return

        _send_json(self, {"ok": False, "error": "not found"}, 404)


class ThreadingHTTPServer(http.server.ThreadingHTTPServer):
    daemon_threads = True


def main():
    bind = os.environ.get("PULSE_CRM_BIND", "127.0.0.1")
    server = ThreadingHTTPServer((bind, CRM_PORT), CrmHandler)
    print(f"[Pulse CRM] connector на http://{bind}:{CRM_PORT} (provider={_load_config().get('provider')})")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        server.shutdown()


if __name__ == "__main__":
    main()
