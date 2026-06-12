#!/usr/bin/env python3
"""Мини-сервер сайта-визитки Pulse.

Отдаёт статические файлы сайта и принимает форму обратной связи
(POST /api/send-mail), отправляя письмо через SMTP Яндекса.

Запуск:
    python server.py            # http://localhost:8080
    python server.py 9000       # свой порт

Настройка почты — в файле mail_config.json рядом со скриптом
(см. mail_config.example.json). Используется «пароль приложения»
Яндекс ID, не основной пароль аккаунта.
"""

import json
import smtplib
import sys
from email.header import Header
from email.mime.text import MIMEText
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

SITE_DIR = Path(__file__).resolve().parent
CONFIG_PATH = SITE_DIR / "mail_config.json"
DEFAULT_PORT = 8080
MAX_BODY_BYTES = 64 * 1024


def load_mail_config():
    """Читает SMTP-настройки; возвращает dict или None, если конфига нет."""
    try:
        with open(CONFIG_PATH, encoding="utf-8") as f:
            config = json.load(f)
    except (OSError, json.JSONDecodeError):
        return None

    required = ("smtp_host", "smtp_port", "smtp_user", "smtp_password", "to_email")
    if not all(config.get(key) for key in required):
        return None
    return config


def send_mail(config, name, contact, message):
    """Отправляет заявку с формы на почту через SMTP (SSL)."""
    body = (
        f"Новая заявка с сайта Pulse\n\n"
        f"Имя: {name}\n"
        f"Контакт: {contact}\n\n"
        f"Сообщение:\n{message or '—'}\n"
    )
    mime = MIMEText(body, "plain", "utf-8")
    mime["Subject"] = Header(f"Заявка с сайта Pulse от {name}", "utf-8")
    mime["From"] = config["smtp_user"]
    mime["To"] = config["to_email"]

    with smtplib.SMTP_SSL(config["smtp_host"], int(config["smtp_port"]), timeout=15) as smtp:
        smtp.login(config["smtp_user"], config["smtp_password"])
        smtp.sendmail(config["smtp_user"], [config["to_email"]], mime.as_string())


class SiteHandler(SimpleHTTPRequestHandler):
    """Статика сайта + endpoint формы обратной связи."""

    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(SITE_DIR), **kwargs)

    def do_POST(self):
        if self.path != "/api/send-mail":
            self.send_error(404, "Not found")
            return

        length = int(self.headers.get("Content-Length", 0))
        if length <= 0 or length > MAX_BODY_BYTES:
            self.send_error(400, "Bad request body")
            return

        try:
            payload = json.loads(self.rfile.read(length).decode("utf-8"))
        except (json.JSONDecodeError, UnicodeDecodeError):
            self.send_error(400, "Invalid JSON")
            return

        name = str(payload.get("name", "")).strip()[:100]
        contact = str(payload.get("contact", "")).strip()[:150]
        message = str(payload.get("message", "")).strip()[:2000]
        if not name or not contact:
            self.send_error(400, "Fields 'name' and 'contact' are required")
            return

        config = load_mail_config()
        if config is None:
            self.log_error("mail_config.json is missing or incomplete")
            self.send_error(503, "Mail is not configured")
            return

        try:
            send_mail(config, name, contact, message)
        except (smtplib.SMTPException, OSError) as exc:
            self.log_error("SMTP error: %s", exc)
            self.send_error(502, "Failed to send mail")
            return

        body = json.dumps({"ok": True}).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_PORT
    if load_mail_config() is None:
        print("[WARN] mail_config.json не найден или заполнен не полностью —")
        print("       форма обратной связи будет отвечать ошибкой 503.")
        print("       Скопируйте mail_config.example.json в mail_config.json")
        print("       и впишите данные почты Яндекса (пароль приложения).")

    server = ThreadingHTTPServer(("0.0.0.0", port), SiteHandler)
    print(f"[INFO] Сайт Pulse запущен: http://localhost:{port}")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n[INFO] Остановлено.")


if __name__ == "__main__":
    main()
