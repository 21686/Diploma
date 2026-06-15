#!/usr/bin/env python3
"""
Pulse Server Setup — HTTP control panel backend (browser) or interactive CLI.
Runs on port 50500. No pip dependencies (stdlib only).

Usage:
  python3 setup.py              — browser wizard (default)
  python3 setup.py --terminal   — interactive terminal setup (no browser needed)
"""
from __future__ import annotations  # Python 3.8 compatibility for X | Y type hints

import http.server
import json
import os
import platform
import queue
import signal
import subprocess
import sys
import threading
import time
import webbrowser
from pathlib import Path

# ── Constants ─────────────────────────────────────────────────────────────────

SETUP_PORT           = 50500
INSTALL_DIR          = Path(__file__).parent.resolve()
BINARY_PATH          = INSTALL_DIR / "bin" / "server"
PID_FILE             = INSTALL_DIR / ".server.pid"
SETUP_DONE_FILE      = INSTALL_DIR / ".setup_done"
SERVER_LOG_FILE      = INSTALL_DIR / "server.log"
POSTGRES_CONTAINER   = "pulse_postgres"
POSTGRES_WAIT_SECS   = 8
SERVER_CONTAINER     = "pulse_server"
SERVER_IMAGE         = "pulse-server:latest"
BACKUP_CONFIG_FILE   = INSTALL_DIR / "backup_config.json"
BACKUP_DEFAULT_DIR   = INSTALL_DIR / "backups"
NGINX_CONTAINER      = "pulse_nginx"
NGINX_CONFIG_FILE    = INSTALL_DIR / "nginx_config.json"
CERTS_DIR            = INSTALL_DIR / "certs"
VERSION_FILE         = INSTALL_DIR / "VERSION"
UPDATES_DIR          = INSTALL_DIR / "updates"
UPDATE_SCRIPT        = INSTALL_DIR / "update.sh"
CRM_CONFIG_FILE      = INSTALL_DIR / "crm_config.json"

# Real (non-root) user who launched the installer — used for desktop shortcuts
_sudo_user = os.environ.get("SUDO_USER", "")
REAL_USER  = _sudo_user if _sudo_user and _sudo_user != "root" else (os.environ.get("USER", "") or "")
REAL_HOME  = Path(f"/home/{REAL_USER}") if REAL_USER and REAL_USER != "root" else Path.home()

# ── Global state ──────────────────────────────────────────────────────────────

_server_process: subprocess.Popen | None = None
_sse_queues: list[queue.Queue] = []
_sse_queues_lock = threading.Lock()
# Phase tracks install progress so polling can recover from missed SSE events
# Values: "" | "docker_done" | "docker_error" | "db_done" | "db_error"
_install_phase: dict = {"v": ""}
_last_backup_at: float = 0.0
# Guards against launching two updates at once; "v" is True while update.sh runs.
_update_in_progress: dict = {"v": False}


# ── Helpers ───────────────────────────────────────────────────────────────────

def _read_http_port() -> int:
    cfg = INSTALL_DIR / "web_config.json"
    if cfg.exists():
        try:
            return int(json.loads(cfg.read_text())["port"])
        except Exception:
            pass
    return 50501


def _load_backup_config() -> dict:
    try:
        if BACKUP_CONFIG_FILE.exists():
            return json.loads(BACKUP_CONFIG_FILE.read_text())
    except Exception:
        pass
    return {
        "enabled":     False,
        "frequency":   "daily",
        "time":        "02:00",
        "day_of_week": 0,
        "folder":      str(BACKUP_DEFAULT_DIR),
        "keep_count":  10,
    }


def _save_backup_config(cfg: dict):
    try:
        BACKUP_CONFIG_FILE.unlink()
    except Exception:
        pass
    BACKUP_CONFIG_FILE.write_text(json.dumps(cfg, indent=2, ensure_ascii=False))
    try:
        BACKUP_CONFIG_FILE.chmod(0o666)
    except Exception:
        pass


def _cleanup_old_backups(folder: str, keep: int):
    try:
        p = Path(folder)
        files = sorted(p.glob("pulse_backup_*.sql"), key=lambda f: f.stat().st_mtime)
        for old in files[:-keep] if keep > 0 else []:
            try:
                old.unlink()
            except Exception:
                pass
    except Exception:
        pass


def _resolve_backup_folder(cfg: dict) -> str:
    """Возвращает абсолютный путь до папки бэкапов.

    Если в конфиге пусто/пробелы — используем BACKUP_DEFAULT_DIR. Это нужно,
    потому что админ-панель может прислать пустую строку: dict.get(..., default)
    в этом случае default не возвращает.
    Относительные пути приводим к абсолютным относительно INSTALL_DIR, иначе
    бэкапы оседали бы в CWD сервера и их было бы трудно найти.
    """
    raw = (cfg.get("folder") or "").strip()
    if not raw:
        return str(BACKUP_DEFAULT_DIR)
    p = Path(raw)
    if not p.is_absolute():
        p = INSTALL_DIR / p
    return str(p)


def _run_backup() -> dict:
    cfg = _load_backup_config()
    db_cfg_path = INSTALL_DIR / "db_config.json"
    try:
        db_cfg = json.loads(db_cfg_path.read_text())
    except Exception:
        return {"ok": False, "error": "db_config.json не найден"}

    db_user = db_cfg.get("user", "pulse")
    db_name = db_cfg.get("dbname", "corporate_system")
    folder  = _resolve_backup_folder(cfg)

    try:
        Path(folder).mkdir(parents=True, exist_ok=True)
    except Exception as e:
        return {"ok": False, "error": f"Не удалось создать директорию '{folder}': {e}"}

    ts       = time.strftime("%Y%m%d_%H%M%S")
    filename = f"pulse_backup_{ts}.sql"
    filepath = Path(folder) / filename

    try:
        r = subprocess.run(
            ["docker", "exec", POSTGRES_CONTAINER,
             "pg_dump", "-U", db_user, "-d", db_name, "--clean"],
            capture_output=True,
            timeout=120,
        )
        if r.returncode != 0:
            err = r.stderr.decode("utf-8", errors="replace")[:400]
            return {"ok": False, "error": err}
        filepath.write_bytes(r.stdout)
    except Exception as e:
        return {"ok": False, "error": str(e)}

    keep = int(cfg.get("keep_count", 10))
    _cleanup_old_backups(folder, keep)

    return {"ok": True, "folder": folder, "file": str(filepath), "size": filepath.stat().st_size}


def _backup_scheduler():
    global _last_backup_at
    while True:
        time.sleep(30)
        cfg = _load_backup_config()
        if not cfg.get("enabled"):
            continue

        now  = time.localtime()
        freq = cfg.get("frequency", "daily")
        bk_time = cfg.get("time", "02:00")
        try:
            bk_hour, bk_min = map(int, bk_time.split(":"))
        except Exception:
            bk_hour, bk_min = 2, 0

        should_run = False
        if freq == "hourly":
            should_run = (now.tm_min == bk_min)
        elif freq == "daily":
            should_run = (now.tm_hour == bk_hour and now.tm_min == bk_min)
        elif freq == "weekly":
            dow = int(cfg.get("day_of_week", 0))
            should_run = (now.tm_wday == dow and now.tm_hour == bk_hour and now.tm_min == bk_min)

        if not should_run:
            continue
        if time.time() - _last_backup_at < 50:
            continue

        _last_backup_at = time.time()
        def _do_scheduled_backup():
            res = _run_backup()
            _log(f"Авто-бэкап: {res}", "success" if res.get("ok") else "error")
        threading.Thread(target=_do_scheduled_backup, daemon=True).start()


def _list_backups(folder: str) -> list[dict]:
    if not (folder or "").strip():
        return []
    try:
        p = Path(folder)
        if not p.exists():
            return []
        files = sorted(p.glob("pulse_backup_*.sql"), key=lambda f: f.stat().st_mtime, reverse=True)
        return [
            {"name": f.name, "size": f.stat().st_size, "mtime": int(f.stat().st_mtime)}
            for f in files
        ]
    except Exception:
        return []


def _run_update(package: str | None = None) -> None:
    """Запускает update.sh и транслирует его вывод в SSE-поток (_log).

    Обновляются бинарник сервера, фронтенд, админка и применяются идемпотентные
    миграции БД. Контейнер postgres и том pgdata не пересоздаются.
    """
    if _update_in_progress["v"]:
        _log("Обновление уже выполняется.", "warning")
        return
    if not UPDATE_SCRIPT.exists():
        _log(f"update.sh не найден: {UPDATE_SCRIPT}", "error")
        return

    _update_in_progress["v"] = True
    _log("Запуск обновления…", "info")
    try:
        cmd = ["bash", str(UPDATE_SCRIPT)]
        if package:
            cmd.append(str(UPDATES_DIR / package) if not os.path.isabs(package) else package)
        proc = subprocess.Popen(
            cmd, cwd=str(INSTALL_DIR),
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, bufsize=1,
        )
        for line in iter(proc.stdout.readline, ""):
            line = line.rstrip()
            if line:
                _log(line, "info")
        proc.wait()
        if proc.returncode == 0:
            _log(f"✓ Обновление завершено. Текущая версия: {_current_version()}", "success")
        else:
            _log(f"✗ Обновление завершилось с ошибкой (код {proc.returncode}).", "error")
    except Exception as e:
        _log(f"Ошибка обновления: {e}", "error")
    finally:
        _update_in_progress["v"] = False


def _read_nginx_config() -> dict:
    try:
        if NGINX_CONFIG_FILE.exists():
            return json.loads(NGINX_CONFIG_FILE.read_text())
    except Exception:
        pass
    return {"enabled": False, "domain": ""}


def _generate_nginx_conf(domain: str) -> str:
    server_name = domain.strip() or "_"
    return (
        "server {\n"
        "    listen 80;\n"
        f"    server_name {server_name};\n"
        "    return 301 https://$host$request_uri;\n"
        "}\n\n"
        "server {\n"
        "    listen 443 ssl;\n"
        f"    server_name {server_name};\n\n"
        "    ssl_certificate     /etc/nginx/certs/server.crt;\n"
        "    ssl_certificate_key /etc/nginx/certs/server.key;\n"
        "    ssl_protocols       TLSv1.2 TLSv1.3;\n"
        "    ssl_ciphers         HIGH:!aNULL:!MD5;\n\n"
        "    client_max_body_size 100M;\n\n"
        "    location / {\n"
        "        proxy_pass         http://pulse_server:50501;\n"
        "        proxy_set_header   Host $host;\n"
        "        proxy_set_header   X-Real-IP $remote_addr;\n"
        "        proxy_set_header   X-Forwarded-For $proxy_add_x_forwarded_for;\n"
        "        proxy_set_header   X-Forwarded-Proto $scheme;\n"
        "        proxy_http_version 1.1;\n"
        "        proxy_set_header   Upgrade $http_upgrade;\n"
        "        proxy_set_header   Connection \"upgrade\";\n"
        "        proxy_read_timeout 86400;\n"
        "    }\n"
        "}\n"
    )


def _generate_self_signed_cert(domain: str):
    CERTS_DIR.mkdir(parents=True, exist_ok=True)
    cert_file = CERTS_DIR / "server.crt"
    key_file  = CERTS_DIR / "server.key"
    if cert_file.exists() and key_file.exists():
        _log("Сертификат уже существует, используем его.", "info")
        return
    cn = domain.strip() or "localhost"
    subj = f"/CN={cn}"
    r = subprocess.run(
        ["openssl", "req", "-x509", "-nodes", "-newkey", "rsa:2048",
         "-keyout", str(key_file), "-out", str(cert_file),
         "-days", "3650", "-subj", subj],
        capture_output=True, text=True,
    )
    if r.returncode != 0:
        _log(f"Предупреждение: не удалось создать сертификат: {r.stderr[:300]}", "warning")
    else:
        try:
            cert_file.chmod(0o644)
            key_file.chmod(0o600)
        except Exception:
            pass
        _log("Самоподписанный SSL-сертификат создан.", "success")


def _desktop_file_content() -> str:
    nginx_cfg = _read_nginx_config()
    if nginx_cfg.get("enabled") and nginx_cfg.get("domain"):
        admin_url = f"https://{nginx_cfg['domain']}/admin"
    elif nginx_cfg.get("enabled"):
        admin_url = "https://localhost/admin"
    else:
        port = _read_http_port()
        admin_url = f"http://localhost:{port}/admin"
    return (
        "[Desktop Entry]\n"
        "Version=1.0\n"
        "Type=Application\n"
        "Name=Pulse — Администратор\n"
        "GenericName=Панель администратора\n"
        "Comment=Pulse Corporate System — панель администратора\n"
        f"Exec=xdg-open {admin_url}\n"
        "Icon=applications-internet\n"
        "Terminal=false\n"
        "Categories=Network;Office;\n"
        "Keywords=pulse;admin;администратор;корпоративный;\n"
        "StartupNotify=false\n"
    )


def _post_install_linux():
    """Create systemd autostart service and desktop shortcut (Linux)."""
    desktop = _desktop_file_content()

    # ── Applications directory (makes app findable in system search) ───────────
    apps_dir = REAL_HOME / ".local" / "share" / "applications"
    try:
        apps_dir.mkdir(parents=True, exist_ok=True)
        app_desktop = apps_dir / "pulse-admin.desktop"
        app_desktop.write_text(desktop)
        app_desktop.chmod(0o644)
        _log("Ярлык добавлен в список приложений.", "success")
    except Exception as e:
        _log(f"Предупреждение: не удалось создать ярлык приложения: {e}", "warning")

    # ── Desktop shortcut ────────────────────────────────────────────────────────
    desktop_dir = REAL_HOME / "Desktop"
    if not desktop_dir.exists():
        # XDG fallback
        try:
            import subprocess as _sp
            xdg = _sp.run(
                ["xdg-user-dir", "DESKTOP"],
                capture_output=True, text=True, timeout=3,
            )
            if xdg.returncode == 0:
                desktop_dir = Path(xdg.stdout.strip())
        except Exception:
            pass

    if desktop_dir.exists():
        try:
            dst = desktop_dir / "Pulse — Администратор.desktop"
            dst.write_text(desktop)
            dst.chmod(0o755)
            # Mark as trusted on GNOME (Ubuntu 22.04+)
            try:
                subprocess.run(
                    ["gio", "set", str(dst), "metadata::trusted", "true"],
                    capture_output=True, timeout=5,
                )
            except Exception:
                pass
            _log("Ярлык размещён на рабочем столе.", "success")
        except Exception as e:
            _log(f"Предупреждение: не удалось создать ярлык на рабочем столе: {e}", "warning")

    # ── Systemd service (autostart on boot) ────────────────────────────────────
    compose_exec = "docker compose"
    try:
        r = subprocess.run(["docker", "compose", "version"], capture_output=True, timeout=5)
        if r.returncode != 0:
            compose_exec = "docker-compose"
    except Exception:
        compose_exec = "docker-compose"

    service = (
        "[Unit]\n"
        "Description=Pulse Corporate System\n"
        "After=docker.service network-online.target\n"
        "Requires=docker.service\n\n"
        "[Service]\n"
        "Type=oneshot\n"
        "RemainAfterExit=yes\n"
        f"WorkingDirectory={INSTALL_DIR}\n"
        f"ExecStart=/bin/bash -c '{compose_exec} up -d'\n"
        f"ExecStop=/bin/bash -c '{compose_exec} down'\n"
        "StandardOutput=journal\n"
        "StandardError=journal\n\n"
        "[Install]\n"
        "WantedBy=multi-user.target\n"
    )
    service_path = Path("/etc/systemd/system/pulse.service")
    try:
        # Write via sudo tee if not root
        result = subprocess.run(
            ["sudo", "tee", str(service_path)],
            input=service.encode(),
            capture_output=True,
            timeout=10,
        )
        if result.returncode == 0:
            subprocess.run(["sudo", "systemctl", "daemon-reload"], capture_output=True, timeout=10)
            subprocess.run(["sudo", "systemctl", "enable", "pulse"], capture_output=True, timeout=10)
            _log("Служба автозапуска pulse.service создана и включена.", "success")
        else:
            raise RuntimeError(result.stderr.decode())
    except Exception as e:
        # Fallback: user-level systemd (loginctl linger required)
        try:
            user_systemd = REAL_HOME / ".config" / "systemd" / "user"
            user_systemd.mkdir(parents=True, exist_ok=True)
            (user_systemd / "pulse.service").write_text(service)
            subprocess.run(["systemctl", "--user", "daemon-reload"], capture_output=True, timeout=10)
            subprocess.run(["systemctl", "--user", "enable", "pulse"], capture_output=True, timeout=10)
            _log("Служба автозапуска создана (пользовательский systemd).", "success")
        except Exception as e2:
            _log(f"Предупреждение: автозапуск не настроен: {e2}", "warning")


def _post_install_windows():
    """Create desktop shortcut and Start Menu entry (Windows)."""
    nginx_cfg = _read_nginx_config()
    if nginx_cfg.get("enabled") and nginx_cfg.get("domain"):
        url = f"https://{nginx_cfg['domain']}/admin"
    elif nginx_cfg.get("enabled"):
        url = "https://localhost/admin"
    else:
        url = f"http://localhost:{_read_http_port()}/admin"
    url_content = f"[InternetShortcut]\nURL={url}\n"
    name = "Pulse — Администратор.url"

    # ── Desktop ─────────────────────────────────────────────────────────────────
    desktop = Path.home() / "Desktop"
    if not desktop.exists():
        desktop = Path(os.environ.get("USERPROFILE", str(Path.home()))) / "Desktop"
    try:
        (desktop / name).write_text(url_content, encoding="utf-8")
        _log("Ярлык размещён на рабочем столе.", "success")
    except Exception as e:
        _log(f"Предупреждение: не удалось создать ярлык: {e}", "warning")

    # ── Start Menu ───────────────────────────────────────────────────────────────
    appdata = os.environ.get("APPDATA", "")
    if appdata:
        start = Path(appdata) / "Microsoft" / "Windows" / "Start Menu" / "Programs"
        try:
            start.mkdir(parents=True, exist_ok=True)
            (start / name).write_text(url_content, encoding="utf-8")
            _log("Приложение добавлено в меню Пуск.", "success")
        except Exception as e:
            _log(f"Предупреждение: не удалось добавить в меню Пуск: {e}", "warning")


def _task_post_install():
    """Called automatically after successful setup."""
    _log("Настройка завершена. Создаём ярлыки и службу автозапуска...", "info")
    system = platform.system()
    if system == "Linux":
        _post_install_linux()
    elif system == "Windows":
        _post_install_windows()
    _broadcast({"type": "INSTALL_COMPLETE", "admin_url": "http://localhost:50501/admin"})


def _server_alive() -> bool:
    try:
        r = subprocess.run(
            ["docker", "inspect", "-f", "{{.State.Running}}", SERVER_CONTAINER],
            capture_output=True, text=True, timeout=5,
        )
        return r.returncode == 0 and r.stdout.strip() == "true"
    except Exception:
        return False


def _compose_cmd() -> list | None:
    """Return the docker compose command prefix available on this system."""
    for check, prefix in [
        (["docker", "compose", "version"], ["docker", "compose"]),
        (["docker-compose",  "--version"],  ["docker-compose"]),
    ]:
        try:
            r = subprocess.run(check, capture_output=True, timeout=5)
            if r.returncode == 0:
                return prefix
        except Exception:
            continue
    return None


def _broadcast(event: dict):
    data = json.dumps(event, ensure_ascii=False)
    with _sse_queues_lock:
        for q in list(_sse_queues):
            try:
                q.put_nowait(data)
            except queue.Full:
                pass


def _log(message: str, level: str = "info"):
    _broadcast({"message": message, "level": level})


# ── Background tasks ──────────────────────────────────────────────────────────

def _task_install_deps():
    """Auto-install Docker Engine + Compose plugin on Linux (Debian/Ubuntu/RHEL)."""
    system = platform.system()
    if system != "Linux":
        _log("Автоустановка поддерживается только на Linux.", "error")
        _broadcast({"type": "DEPS_ERROR"})
        return

    _log("Начинаем установку зависимостей...", "info")

    if os.geteuid() != 0:
        _log("Для установки необходимы права суперпользователя (sudo).", "error")
        _log("Запустите инсталлер командой: sudo python3 setup.py", "error")
        _broadcast({"type": "DEPS_ERROR"})
        return

    has_apt = subprocess.run(["which", "apt-get"], capture_output=True).returncode == 0
    has_dnf = subprocess.run(["which", "dnf"],     capture_output=True).returncode == 0
    has_yum = subprocess.run(["which", "yum"],     capture_output=True).returncode == 0

    def _run(cmd: list, desc: str) -> bool:
        _log(f"→ {desc}", "info")
        proc = subprocess.Popen(
            cmd,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
            env={**os.environ, "DEBIAN_FRONTEND": "noninteractive"},
        )
        for line in proc.stdout:
            line = line.rstrip()
            if line:
                _log(line, "info")
        proc.wait()
        if proc.returncode != 0:
            _log(f"✗ Ошибка: {' '.join(cmd[:3])}", "error")
            return False
        return True

    # Check if Docker is already installed
    docker_check = subprocess.run(["docker", "version"], capture_output=True)
    if docker_check.returncode == 0:
        _log("Docker уже установлен.", "info")
    else:
        _log("Устанавливаем Docker Engine...", "info")
        get_docker_script = INSTALL_DIR / "_get-docker.sh"
        try:
            import urllib.request
            _log("Загружаем скрипт установки Docker (get.docker.com)...", "info")
            urllib.request.urlretrieve("https://get.docker.com", str(get_docker_script))
            get_docker_script.chmod(0o755)
            ok = _run(["sh", str(get_docker_script)], "Установка Docker")
        except Exception as e:
            _log(f"Не удалось загрузить get.docker.com: {e}. Устанавливаем из системного репозитория.", "warning")
            ok = False
        finally:
            try:
                get_docker_script.unlink()
            except Exception:
                pass

        if not ok:
            # Fallback: install docker.io from distro repo
            if has_apt:
                ok = (
                    _run(["apt-get", "update", "-y"], "apt-get update") and
                    _run(["apt-get", "install", "-y", "docker.io", "docker-compose-plugin"],
                         "Установка docker.io + docker-compose-plugin")
                )
            elif has_dnf:
                ok = _run(["dnf", "install", "-y", "docker-ce", "docker-ce-cli",
                            "containerd.io", "docker-buildx-plugin", "docker-compose-plugin"],
                           "Установка Docker (dnf)")
            elif has_yum:
                ok = _run(["yum", "install", "-y", "docker-ce", "docker-ce-cli",
                            "containerd.io", "docker-compose-plugin"],
                           "Установка Docker (yum)")
            else:
                _log("Не найден поддерживаемый менеджер пакетов (apt/dnf/yum).", "error")
                ok = False

            if not ok:
                _broadcast({"type": "DEPS_ERROR"})
                return

    # Enable and start Docker daemon
    _log("Запускаем службу Docker...", "info")
    subprocess.run(["systemctl", "enable", "docker"], capture_output=True)
    subprocess.run(["systemctl", "start",  "docker"], capture_output=True)
    time.sleep(2)

    # Add real user to docker group
    if REAL_USER and REAL_USER != "root":
        subprocess.run(["usermod", "-aG", "docker", REAL_USER], capture_output=True)
        _log(f"Пользователь '{REAL_USER}' добавлен в группу docker.", "info")
        _log("Чтобы запускать Docker без sudo — перезайдите в систему.", "info")

    # Verify Docker responds
    verify = subprocess.run(["docker", "version"], capture_output=True, timeout=10)
    if verify.returncode != 0:
        _log("Docker установлен, но демон не отвечает. Попробуйте перезагрузить систему.", "error")
        _broadcast({"type": "DEPS_ERROR"})
        return

    # Ensure Docker Compose is available
    compose_ok = False
    for cmd in [["docker", "compose", "version"], ["docker-compose", "--version"]]:
        try:
            if subprocess.run(cmd, capture_output=True, timeout=5).returncode == 0:
                compose_ok = True
                break
        except Exception:
            continue

    if not compose_ok:
        _log("Docker Compose не найден, устанавливаем плагин...", "info")
        if has_apt:
            _run(["apt-get", "install", "-y", "docker-compose-plugin"], "Установка docker-compose-plugin")
        elif has_dnf:
            _run(["dnf", "install", "-y", "docker-compose-plugin"], "Установка docker-compose-plugin")
        elif has_yum:
            _run(["yum", "install", "-y", "docker-compose-plugin"], "Установка docker-compose-plugin")

    # ── coturn (TURN server for WebRTC / Телемост) ──────────────────────────
    _log("Устанавливаем coturn (TURN-сервер для Телемоста)...", "info")

    coturn_check = subprocess.run(["which", "turnserver"], capture_output=True)
    if coturn_check.returncode == 0:
        _log("coturn уже установлен.", "info")
    else:
        if has_apt:
            ok_coturn = (
                _run(["apt-get", "update", "-y"], "apt-get update") and
                _run(["apt-get", "install", "-y", "coturn"], "Установка coturn")
            )
        elif has_dnf:
            ok_coturn = _run(["dnf", "install", "-y", "coturn"], "Установка coturn (dnf)")
        elif has_yum:
            ok_coturn = _run(["yum", "install", "-y", "coturn"], "Установка coturn (yum)")
        else:
            ok_coturn = False

        if not ok_coturn:
            _log("Не удалось установить coturn. Телемост будет работать только в локальной сети.", "warning")

    # Configure coturn if config doesn't already have external-ip set
    turnconf_path = "/etc/turnserver.conf"
    try:
        existing_conf = open(turnconf_path).read() if os.path.exists(turnconf_path) else ""
        if "external-ip" not in existing_conf:
            _log("Определяем публичный IP для настройки coturn...", "info")
            try:
                import urllib.request as _urllib_req
                public_ip = _urllib_req.urlopen("https://ifconfig.me", timeout=10).read().decode().strip()
            except Exception:
                public_ip = "127.0.0.1"
                _log("Не удалось определить публичный IP, используем 127.0.0.1. Исправьте external-ip в /etc/turnserver.conf вручную.", "warning")

            turnserver_conf = f"""# Pulse TURN server configuration
# Auto-generated by Pulse installer

listening-port=3478
external-ip={public_ip}
min-port=49152
max-port=65535
realm=pulse
server-name=pulse
lt-cred-mech
user=pulse:pulse2024
log-file=/var/log/turnserver.log
no-stdout-log
no-tlsv1
no-tlsv1_1
"""
            try:
                with open(turnconf_path, "w") as f:
                    f.write(turnserver_conf)
                _log(f"✓ /etc/turnserver.conf записан (external-ip={public_ip}).", "info")
            except Exception as e:
                _log(f"Не удалось записать {turnconf_path}: {e}", "warning")
        else:
            _log("coturn уже настроен (external-ip найден в конфиге).", "info")
    except Exception as e:
        _log(f"Ошибка при настройке coturn: {e}", "warning")

    # Enable coturn service startup
    try:
        default_coturn = "/etc/default/coturn"
        with open(default_coturn, "w") as f:
            f.write("TURNSERVER_ENABLED=1\n")
    except Exception:
        pass

    subprocess.run(["systemctl", "enable", "coturn"], capture_output=True)
    subprocess.run(["systemctl", "start",  "coturn"], capture_output=True)

    # Open firewall ports for coturn if ufw is active
    ufw_check = subprocess.run(["ufw", "status"], capture_output=True, text=True)
    if ufw_check.returncode == 0 and "active" in ufw_check.stdout.lower():
        _log("Открываем порты coturn в ufw (3478, 49152-65535/udp)...", "info")
        subprocess.run(["ufw", "allow", "3478/tcp"], capture_output=True)
        subprocess.run(["ufw", "allow", "3478/udp"], capture_output=True)
        subprocess.run(["ufw", "allow", "49152:65535/udp"], capture_output=True)

    _log("✓ Все зависимости установлены!", "success")
    _broadcast({"type": "DEPS_DONE"})


def _task_docker_start():
    import socket as _socket
    db_port = 5432
    try:
        _cfg = json.loads((INSTALL_DIR / "db_config.json").read_text())
        db_port = int(_cfg.get("port", 5432))
    except Exception:
        pass
    with _socket.socket(_socket.AF_INET, _socket.SOCK_STREAM) as _s:
        _s.settimeout(1)
        if _s.connect_ex(("localhost", db_port)) == 0:
            _log(f"✗ Порт {db_port} уже занят другим процессом PostgreSQL.", "error")
            _log(f"  Вариант 1: sudo systemctl stop postgresql", "error")
            _log(f"  Вариант 2: укажите другой порт (например 5433) в настройках базы данных и попробуйте снова.", "error")
            _broadcast({"type": "DOCKER_ERROR"})
            return

    _log("Запуск PostgreSQL через Docker Compose...", "info")
    compose_cmd = None
    for check, prefix in [
        (["docker", "compose", "version"], ["docker", "compose"]),
        (["docker-compose",  "--version"],  ["docker-compose"]),
    ]:
        try:
            r = subprocess.run(check, capture_output=True, timeout=5)
            if r.returncode == 0:
                compose_cmd = prefix
                break
        except Exception:
            continue

    if compose_cmd is None:
        _log("Docker Compose не найден, пробуем установить...", "warning")

        def _try_compose() -> list | None:
            env = {**os.environ, "DEBIAN_FRONTEND": "noninteractive"}
            # 1. apt docker-compose-plugin (Ubuntu 22.04+ / Docker CE repo)
            subprocess.run(["apt-get", "install", "-y", "-qq", "docker-compose-plugin"],
                           capture_output=True, timeout=120, env=env)
            if subprocess.run(["docker", "compose", "version"],
                               capture_output=True, timeout=5).returncode == 0:
                return ["docker", "compose"]

            # 2. Download standalone binary from GitHub
            _log("Скачиваем docker-compose binary с GitHub...", "info")
            import urllib.request as _ur
            import stat as _stat
            arch = subprocess.run(["uname", "-m"], capture_output=True,
                                  text=True).stdout.strip() or "x86_64"
            ver  = "v2.27.1"
            url  = f"https://github.com/docker/compose/releases/download/{ver}/docker-compose-linux-{arch}"
            dst  = "/usr/local/bin/docker-compose"
            try:
                _ur.urlretrieve(url, dst)
                os.chmod(dst, os.stat(dst).st_mode | _stat.S_IEXEC | _stat.S_IXGRP | _stat.S_IXOTH)
                if subprocess.run(["docker-compose", "--version"],
                                   capture_output=True, timeout=5).returncode == 0:
                    return ["docker-compose"]
            except Exception as e:
                _log(f"Не удалось скачать binary: {e}", "warning")

            # 3. Add Docker CE apt repo and retry
            _log("Добавляем репозиторий Docker CE...", "info")
            try:
                codename = subprocess.run(
                    ["bash", "-c", ". /etc/os-release && echo ${VERSION_CODENAME:-focal}"],
                    capture_output=True, text=True).stdout.strip() or "focal"
                gpg_dir = "/etc/apt/keyrings"
                os.makedirs(gpg_dir, exist_ok=True)
                subprocess.run(
                    ["bash", "-c",
                     f"curl -fsSL https://download.docker.com/linux/ubuntu/gpg"
                     f" | gpg --dearmor -o {gpg_dir}/docker.gpg"],
                    capture_output=True, timeout=30)
                with open("/etc/apt/sources.list.d/docker-ce.list", "w") as f:
                    f.write(
                        f"deb [arch=amd64 signed-by={gpg_dir}/docker.gpg] "
                        f"https://download.docker.com/linux/ubuntu {codename} stable\n"
                    )
                subprocess.run(["apt-get", "update", "-qq"],
                               capture_output=True, timeout=120, env=env)
                subprocess.run(["apt-get", "install", "-y", "-qq", "docker-compose-plugin"],
                               capture_output=True, timeout=180, env=env)
                if subprocess.run(["docker", "compose", "version"],
                                   capture_output=True, timeout=5).returncode == 0:
                    return ["docker", "compose"]
            except Exception as e:
                _log(f"Ошибка добавления репозитория: {e}", "warning")

            return None

        compose_cmd = _try_compose()

        if compose_cmd is None:
            _log("Docker Compose установить не удалось. Установите вручную:", "error")
            _log("  curl -SL https://github.com/docker/compose/releases/download/"
                 "v2.27.1/docker-compose-linux-x86_64 \\", "error")
            _log("       -o /usr/local/bin/docker-compose && "
                 "chmod +x /usr/local/bin/docker-compose", "error")
            _install_phase["v"] = "docker_error"
            _broadcast({"type": "DOCKER_ERROR"})
            return
        _log(f"Docker Compose готов: {' '.join(compose_cmd)}", "success")

    dc_file = INSTALL_DIR / "docker-compose.yml"
    if not dc_file.exists():
        _log("docker-compose.yml не найден в директории установки.", "error")
        _install_phase["v"] = "docker_error"
        _broadcast({"type": "DOCKER_ERROR"})
        return

    # Remove any existing container with the same name to avoid name conflicts
    _log("Остановка существующего контейнера (если есть)...", "info")
    subprocess.run(
        ["docker", "rm", "-f", POSTGRES_CONTAINER],
        capture_output=True,
    )

    cmd = compose_cmd + ["-f", str(dc_file), "up", "-d", "postgres"]
    _log(f"Выполняю: {' '.join(cmd)}", "info")

    proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        cwd=str(INSTALL_DIR),
    )
    for line in proc.stdout:
        line = line.rstrip()
        if line:
            _log(line, "info")
    proc.wait()

    if proc.returncode != 0:
        _log(f"Docker Compose завершился с кодом {proc.returncode}", "error")
        _broadcast({"type": "DOCKER_ERROR"})
        _install_phase["v"] = "docker_error"
        return

    # Wait for pg_isready instead of a fixed sleep
    _log("Ожидание готовности PostgreSQL...", "info")
    ready = False
    for attempt in range(30):
        try:
            r = subprocess.run(
                ["docker", "exec", POSTGRES_CONTAINER, "pg_isready"],
                capture_output=True, timeout=5,
            )
            if r.returncode == 0:
                ready = True
                break
        except Exception:
            pass
        time.sleep(1)
        if attempt % 5 == 4:
            _log(f"  Ещё ожидаем PostgreSQL ({attempt + 1}/30)...", "info")

    if not ready:
        _log("✗ PostgreSQL не стал доступен за 30 секунд.", "error")
        _broadcast({"type": "DOCKER_ERROR"})
        _install_phase["v"] = "docker_error"
        return

    _log("✓ PostgreSQL готов к работе.", "success")
    _install_phase["v"] = "docker_done"
    _broadcast({"type": "DOCKER_DONE"})


def _task_build_server_image() -> bool:
    _log("Сборка Docker-образа сервера...", "info")
    # Dockerfile.server lives in INSTALL_DIR (copied there by the installer)
    dockerfile = INSTALL_DIR / "Dockerfile.server"
    if not dockerfile.exists():
        # Fallback: project root (dev environment)
        dockerfile = INSTALL_DIR.parent / "Dockerfile.server"
    if not dockerfile.exists():
        _log(f"Dockerfile.server не найден в {INSTALL_DIR}", "error")
        return False

    # Clean dangling layers and build cache from previous deployments
    subprocess.run(
        ["docker", "system", "prune", "-f"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )

    cmd = [
        "docker", "build",
        "-f", str(dockerfile),
        "-t", SERVER_IMAGE,
        str(INSTALL_DIR),
    ]
    _log(f"Выполняю: {' '.join(cmd)}", "info")

    proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    for line in proc.stdout:
        line = line.rstrip()
        if line:
            _log(line, "info")
    proc.wait()

    if proc.returncode != 0:
        _log(f"Ошибка сборки образа (код {proc.returncode})", "error")
        return False

    _log("✓ Образ pulse-server:latest собран.", "success")
    return True


def _task_db_init(db: dict):
    schema_path = INSTALL_DIR / "schema.sql"
    config_path = INSTALL_DIR / "install_config.json"

    # Step 1 — obtain schema.sql
    # Priority: pre-bundled schema.sql > generate via binary
    def _fail(msg: str):
        _log(msg, "error")
        _install_phase["v"] = "db_error"
        _broadcast({"type": "DB_ERROR"})

    if schema_path.exists() and schema_path.stat().st_size > 100:
        _log(f"Используется готовый schema.sql ({schema_path.stat().st_size} байт).", "success")
    else:
        _log("Генерация схемы базы данных через серверный бинарник...", "info")
        if not BINARY_PATH.exists():
            _fail(f"Серверный бинарник не найден: {BINARY_PATH}")
            return
        try:
            result = subprocess.run(
                [str(BINARY_PATH)],
                input=f"1\n{config_path}\n{schema_path}\n4\n",
                capture_output=True,
                text=True,
                cwd=str(INSTALL_DIR),
                timeout=30,
            )
            if not schema_path.exists() or schema_path.stat().st_size < 100:
                _fail(
                    "schema.sql не создан. Возможно, бинарник собран под другую ОС. "
                    "Запустите build_installer.sh на машине сборки чтобы включить "
                    "готовый schema.sql в пакет. "
                    f"Вывод бинарника: {result.stdout[:300]}"
                )
                return
            _log(f"schema.sql создан ({schema_path.stat().st_size} байт).", "success")
        except Exception as e:
            _fail(f"Ошибка генерации схемы: {e}")
            return

    # Step 2 — create DB user and database
    _log("Создание пользователя и базы данных...", "info")
    db_user = db.get("user", "pulse")
    db_pass = db.get("password", "")
    db_name = db.get("dbname", "corporate_system")

    setup_sql = (
        f"DO $$ BEGIN IF NOT EXISTS (SELECT FROM pg_roles WHERE rolname='{db_user}') "
        f"THEN CREATE USER {db_user} WITH PASSWORD '{db_pass}'; END IF; END $$; "
        f"SELECT 'CREATE DATABASE {db_name}' WHERE NOT EXISTS "
        f"(SELECT FROM pg_database WHERE datname='{db_name}')\\gexec "
        f"GRANT ALL PRIVILEGES ON DATABASE {db_name} TO {db_user};"
    )
    r = subprocess.run(
        ["docker", "exec", POSTGRES_CONTAINER,
         "psql", "-U", "postgres", "-c", setup_sql],
        capture_output=True, text=True,
    )
    if r.returncode != 0:
        _log(f"Предупреждение при создании пользователя: {r.stderr[:300]}", "warning")
    else:
        _log("Пользователь и база данных созданы.", "success")

    # Step 3 — copy and apply main schema
    _log("Применение основной схемы...", "info")
    subprocess.run(
        ["docker", "cp", str(schema_path), f"{POSTGRES_CONTAINER}:/tmp/schema.sql"],
        capture_output=True,
    )
    r = subprocess.run(
        ["docker", "exec", POSTGRES_CONTAINER,
         "psql", "-U", db_user, "-d", db_name, "-f", "/tmp/schema.sql"],
        capture_output=True, text=True,
    )
    if r.returncode != 0:
        _log(f"Предупреждение при применении схемы: {r.stderr[:300]}", "warning")
    else:
        _log("Основная схема применена.", "success")

    # Step 4 — apply additional schemas
    extra_schemas = ["mail_schema.sql", "calendar_schema.sql", "file_server_schema.sql"]
    sql_dir = INSTALL_DIR / "sql"
    for schema_file in extra_schemas:
        src = sql_dir / schema_file
        if not src.exists():
            _log(f"Файл {schema_file} не найден, пропускаю.", "warning")
            continue
        _log(f"Применение {schema_file}...", "info")
        subprocess.run(
            ["docker", "cp", str(src), f"{POSTGRES_CONTAINER}:/tmp/{schema_file}"],
            capture_output=True,
        )
        r = subprocess.run(
            ["docker", "exec", POSTGRES_CONTAINER,
             "psql", "-U", db_user, "-d", db_name, "-f", f"/tmp/{schema_file}"],
            capture_output=True, text=True,
        )
        if r.returncode != 0:
            _log(f"Предупреждение при применении {schema_file}: {r.stderr[:300]}", "warning")
        else:
            _log(f"{schema_file} применён.", "success")

    # Step 5 — create admin account
    install_cfg_path = INSTALL_DIR / "install_config.json"
    if install_cfg_path.exists():
        try:
            install_cfg = json.loads(install_cfg_path.read_text())
            adm = install_cfg.get("admin", {})
            adm_name  = adm.get("name", "Администратор")
            adm_email = adm.get("email", "admin@pulse.local")
            adm_pass  = adm.get("password", "admin")
            _log(f"Создание учётной записи администратора ({adm_email})...", "info")
            insert_sql = (
                f"INSERT INTO Admins (full_name, email, password_hash) "
                f"VALUES ('{adm_name}', '{adm_email}', '{adm_pass}') "
                f"ON CONFLICT (email) DO UPDATE SET password_hash = EXCLUDED.password_hash;"
            )
            r = subprocess.run(
                ["docker", "exec", POSTGRES_CONTAINER,
                 "psql", "-U", db_user, "-d", db_name, "-c", insert_sql],
                capture_output=True, text=True,
            )
            if r.returncode != 0:
                _log(f"Предупреждение при создании администратора: {r.stderr[:300]}", "warning")
            else:
                _log("Администратор создан.", "success")
        except Exception as e:
            _log(f"Предупреждение: не удалось создать администратора: {e}", "warning")

    # Step 6 — mark setup as done
    SETUP_DONE_FILE.touch()
    _log("База данных инициализирована.", "success")
    _install_phase["v"] = "db_done"
    _broadcast({"type": "DB_DONE"})

    # Step 7 — auto-start server container
    _log("Запуск сервера в Docker...", "info")
    dc_file = INSTALL_DIR / "docker-compose.yml"
    cc = _compose_cmd()
    if cc and dc_file.exists():
        # Build image if needed
        ri = subprocess.run(
            ["docker", "image", "inspect", SERVER_IMAGE],
            capture_output=True,
        )
        if ri.returncode != 0:
            _task_build_server_image()
        proc = subprocess.Popen(
            cc + ["-f", str(dc_file), "up", "-d", "server"],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
            cwd=str(INSTALL_DIR),
        )
        for line in proc.stdout:
            line = line.rstrip()
            if line:
                _log(line, "info")
        proc.wait()
        if proc.returncode == 0:
            _log("✓ Сервер запущен.", "success")
        else:
            _log("Предупреждение: сервер не запустился автоматически.", "warning")

    # Step 7b — start Nginx if HTTPS is enabled
    nginx_cfg = _read_nginx_config()
    if nginx_cfg.get("enabled"):
        _log("Генерация SSL-сертификата...", "info")
        _generate_self_signed_cert(nginx_cfg.get("domain", ""))
        _log("Запуск Nginx...", "info")
        cc2 = _compose_cmd()
        dc_file2 = INSTALL_DIR / "docker-compose.yml"
        if cc2 and dc_file2.exists():
            proc2 = subprocess.Popen(
                cc2 + ["-f", str(dc_file2), "up", "-d", "nginx"],
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                cwd=str(INSTALL_DIR),
            )
            for line in proc2.stdout:
                line = line.rstrip()
                if line:
                    _log(line, "info")
            proc2.wait()
            if proc2.returncode == 0:
                domain = nginx_cfg.get("domain", "") or "сервер"
                _log(f"✓ Nginx запущен. HTTPS: https://{domain}/", "success")
            else:
                _log("Предупреждение: Nginx не запустился автоматически.", "warning")

    # Step 8 — post-install (shortcuts, autostart service)
    _task_post_install()
    _log("Установка полностью завершена!", "success")


# ── Request handler ───────────────────────────────────────────────────────────

def _cors_headers(handler):
    handler.send_header("Access-Control-Allow-Origin", "*")
    handler.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
    handler.send_header("Access-Control-Allow-Headers", "Content-Type")


def _send_json(handler, data: dict, status: int = 200):
    body = json.dumps(data, ensure_ascii=False).encode("utf-8")
    handler.send_response(status)
    handler.send_header("Content-Type", "application/json; charset=utf-8")
    handler.send_header("Content-Length", str(len(body)))
    _cors_headers(handler)
    handler.end_headers()
    handler.wfile.write(body)


def _read_body(handler) -> dict:
    length = int(handler.headers.get("Content-Length", 0))
    if length == 0:
        return {}
    raw = handler.rfile.read(length)
    return json.loads(raw)


# ── Version / update helpers ───────────────────────────────────────────────────

def _current_version() -> str:
    try:
        if VERSION_FILE.exists():
            return VERSION_FILE.read_text(encoding="utf-8").strip() or "unknown"
    except Exception:
        pass
    return "unknown"


def _list_update_packages() -> list[dict]:
    """Список загруженных пакетов обновления в /opt/pulse/updates."""
    try:
        if not UPDATES_DIR.exists():
            return []
        pkgs = sorted(UPDATES_DIR.glob("pulse-update-*.tar.gz"),
                      key=lambda f: f.stat().st_mtime, reverse=True)
        return [{"name": p.name, "size": p.stat().st_size, "mtime": int(p.stat().st_mtime)}
                for p in pkgs]
    except Exception:
        return []


# ── CRM connector config ────────────────────────────────────────────────────────
# Управление конфигом read-only CRM-коннектора (crm_config.json). Сам коннектор
# (crm_connector.py, отдельный сервис) читает файл при каждом запросе, поэтому
# изменения применяются без перезапуска.

def _load_crm_config() -> dict:
    try:
        if CRM_CONFIG_FILE.exists():
            cfg = json.loads(CRM_CONFIG_FILE.read_text(encoding="utf-8"))
            cfg.pop("_help", None)
            return cfg
    except Exception:
        pass
    return {"provider": "demo", "cache_ttl": 30, "bitrix24": {"webhook_url": ""}}


def _save_crm_config(body: dict) -> dict:
    cfg = _load_crm_config()
    provider = body.get("provider", cfg.get("provider", "demo"))
    if provider not in ("demo", "bitrix24", "amocrm"):
        provider = "demo"
    cfg["provider"] = provider
    if "cache_ttl" in body:
        try:
            cfg["cache_ttl"] = max(1, int(body["cache_ttl"]))
        except Exception:
            pass
    cfg.setdefault("bitrix24", {})
    cfg["bitrix24"]["webhook_url"] = (body.get("webhook_url") or "").strip()
    cfg.setdefault("amocrm", {})
    cfg["amocrm"]["subdomain"] = (body.get("amo_subdomain") or "").strip()
    cfg["amocrm"]["access_token"] = (body.get("amo_token") or "").strip()
    cfg["amocrm"].setdefault("currency", "RUB")
    CRM_CONFIG_FILE.write_text(json.dumps(cfg, ensure_ascii=False, indent=2),
                               encoding="utf-8")
    try:
        CRM_CONFIG_FILE.chmod(0o664)
    except Exception:
        pass
    return cfg


def _test_crm_config() -> dict:
    """Быстрая проверка доступности CRM по текущему конфигу."""
    cfg = _load_crm_config()
    provider = cfg.get("provider", "demo")
    if provider == "demo":
        return {"ok": True, "provider": "demo", "message": "Демо-режим: данные доступны."}
    if provider == "bitrix24":
        url = (cfg.get("bitrix24", {}).get("webhook_url") or "").strip()
        if not url:
            return {"ok": False, "error": "Не задан webhook_url Bitrix24."}
        try:
            import urllib.request as _u
            endpoint = url.rstrip("/") + "/crm.deal.list.json?start=0"
            with _u.urlopen(endpoint, timeout=12) as r:
                data = json.loads(r.read().decode("utf-8"))
            if "error" in data:
                return {"ok": False, "error": f"Bitrix24: {data.get('error_description', data['error'])}"}
            total = data.get("total", len(data.get("result", [])))
            return {"ok": True, "provider": "bitrix24", "message": f"Подключение успешно. Сделок: {total}."}
        except Exception as e:
            return {"ok": False, "error": f"Не удалось обратиться к Bitrix24: {e}"}
    if provider == "amocrm":
        amo = cfg.get("amocrm", {})
        sub = (amo.get("subdomain") or "").strip()
        tok = (amo.get("access_token") or "").strip()
        if not sub or not tok:
            return {"ok": False, "error": "Укажите поддомен и токен amoCRM."}
        try:
            import urllib.request as _u
            req = _u.Request(f"https://{sub}.amocrm.ru/api/v4/account", method="GET")
            req.add_header("Authorization", f"Bearer {tok}")
            with _u.urlopen(req, timeout=12) as r:
                data = json.loads(r.read().decode("utf-8"))
            name = data.get("name", sub)
            return {"ok": True, "provider": "amocrm", "message": f"Подключено к аккаунту «{name}»."}
        except Exception as e:
            return {"ok": False, "error": f"Не удалось обратиться к amoCRM: {e}"}
    return {"ok": False, "error": f"Неизвестный провайдер: {provider}"}


# ── Admin-token authentication ─────────────────────────────────────────────────
# Эндпоинты бэкапа и обновления проксируются наружу через nginx (/manage/),
# поэтому защищаем их тем же админ-токеном, что и панель администратора.
# Токен — опаковая строка из таблицы AdminSessions; валидируем его через psql
# внутри контейнера postgres (отдельного подключения у setup.py нет).

def _extract_token(handler) -> str:
    auth = handler.headers.get("Authorization", "") or ""
    if auth.startswith("Bearer "):
        return auth[7:].strip()
    hdr = (handler.headers.get("X-Admin-Token", "") or "").strip()
    if hdr:
        return hdr
    # EventSource (SSE) не умеет слать заголовки — допускаем токен в query (?token=).
    try:
        from urllib.parse import urlparse, parse_qs
        q = parse_qs(urlparse(handler.path).query)
        return (q.get("token", [""])[0] or "").strip()
    except Exception:
        return ""


_TOKEN_CHARS = set(
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")


def _validate_admin_token(handler) -> bool:
    token = _extract_token(handler)
    # Токены — случайные строки из [A-Za-z0-9_-] (uuid-like, ~64 символа).
    # Ограничение набора символов делает безопасной прямую подстановку в SQL:
    # ни кавычек, ни обратного слэша, ни ';' в токене быть не может.
    if not token or len(token) > 128 or any(c not in _TOKEN_CHARS for c in token):
        return False
    try:
        db_cfg = json.loads((INSTALL_DIR / "db_config.json").read_text())
    except Exception:
        return False
    db_user = db_cfg.get("user", "pulse")
    db_name = db_cfg.get("dbname", "corporate_system")
    query = ("SELECT 1 FROM adminsessions "
             f"WHERE token = '{token}' AND expires_at > extract(epoch from now())")
    try:
        r = subprocess.run(
            ["docker", "exec", POSTGRES_CONTAINER,
             "psql", "-U", db_user, "-d", db_name, "-tAX", "-c", query],
            capture_output=True, timeout=10,
        )
        return r.returncode == 0 and r.stdout.decode("utf-8", "replace").strip() == "1"
    except Exception:
        return False


def _require_admin(handler) -> bool:
    """Возвращает True если запрос авторизован; иначе сам отвечает 401."""
    if _validate_admin_token(handler):
        return True
    _send_json(handler, {"ok": False, "error": "unauthorized"}, status=401)
    return False


class SetupHandler(http.server.BaseHTTPRequestHandler):

    def log_message(self, fmt, *args):  # suppress default access log
        pass

    def do_OPTIONS(self):
        self.send_response(204)
        _cors_headers(self)
        self.end_headers()

    def do_GET(self):
        path = self.path.split("?")[0]

        if path == "/" or path == "/index.html":
            html_file = INSTALL_DIR / "setup.html"
            if html_file.exists():
                body = html_file.read_bytes()
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                _cors_headers(self)
                self.end_headers()
                self.wfile.write(body)
            else:
                self.send_response(404)
                self.end_headers()
            return

        if path == "/api/prereq":
            import socket as _socket
            docker_ok  = False
            compose_ok = False
            port_free  = False
            try:
                r = subprocess.run(["docker", "version"], capture_output=True, timeout=5)
                docker_ok = (r.returncode == 0)
            except Exception:
                pass
            if docker_ok:
                for cmd in [["docker", "compose", "version"], ["docker-compose", "--version"]]:
                    try:
                        r = subprocess.run(cmd, capture_output=True, timeout=5)
                        if r.returncode == 0:
                            compose_ok = True
                            break
                    except Exception:
                        continue
            try:
                with _socket.socket(_socket.AF_INET, _socket.SOCK_STREAM) as s:
                    s.settimeout(1)
                    port_free = (s.connect_ex(("localhost", 50501)) != 0)
            except Exception:
                port_free = True
            # can_auto_install: Linux + running as root (or sudo)
            can_auto_install = (platform.system() == "Linux" and os.geteuid() == 0)
            _send_json(self, {
                "docker":           docker_ok,
                "compose":          compose_ok,
                "port_free":        port_free,
                "can_auto_install": can_auto_install,
            })
            return

        if path == "/api/status":
            _send_json(self, {
                "configured":     SETUP_DONE_FILE.exists(),
                "server_running": _server_alive(),
                "install_dir":    str(INSTALL_DIR),
                "http_port":      _read_http_port(),
                "phase":          _install_phase["v"],
            })
            return

        if path == "/api/server/log":
            log_path = INSTALL_DIR / "server.log"
            lines = []
            try:
                if log_path.exists():
                    with log_path.open(encoding="utf-8", errors="replace") as f:
                        lines = f.readlines()[-60:]
                    lines = [l.rstrip() for l in lines]
            except Exception:
                pass
            _send_json(self, {"lines": lines})
            return

        if path == "/api/version":
            _send_json(self, {"version": _current_version()})
            return

        if path == "/api/update/status":
            if not _require_admin(self):
                return
            _send_json(self, {
                "version":  _current_version(),
                "packages": _list_update_packages(),
                "running":  _update_in_progress["v"],
            })
            return

        if path == "/api/crm/config":
            if not _require_admin(self):
                return
            cfg = _load_crm_config()
            amo = cfg.get("amocrm", {})
            _send_json(self, {
                "provider":      cfg.get("provider", "demo"),
                "webhook_url":   cfg.get("bitrix24", {}).get("webhook_url", ""),
                "amo_subdomain": amo.get("subdomain", ""),
                "amo_token":     amo.get("access_token", ""),
                "cache_ttl":     cfg.get("cache_ttl", 30),
            })
            return

        if path == "/api/backup/config":
            if not _require_admin(self):
                return
            _send_json(self, _load_backup_config())
            return

        if path == "/api/backup/list":
            if not _require_admin(self):
                return
            cfg = _load_backup_config()
            folder = _resolve_backup_folder(cfg)
            _send_json(self, {"folder": folder, "backups": _list_backups(folder)})
            return

        if path == "/api/events":
            # При доступе снаружи (через nginx /manage/, помечено X-Pulse-Proxied)
            # требуем админ-токен. Мастер установки на localhost ходит напрямую
            # без этого заголовка и токена ещё не имеет — там поток открыт.
            if self.headers.get("X-Pulse-Proxied") and not _validate_admin_token(self):
                _send_json(self, {"ok": False, "error": "unauthorized"}, status=401)
                return
            q: queue.Queue = queue.Queue(maxsize=200)
            with _sse_queues_lock:
                _sse_queues.append(q)

            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-cache")
            self.send_header("X-Accel-Buffering", "no")
            _cors_headers(self)
            self.end_headers()

            try:
                while True:
                    try:
                        data = q.get(timeout=30)
                        self.wfile.write(f"data: {data}\n\n".encode("utf-8"))
                        self.wfile.flush()
                    except queue.Empty:
                        # heartbeat
                        self.wfile.write(b": ping\n\n")
                        self.wfile.flush()
            except (BrokenPipeError, ConnectionResetError, OSError):
                pass
            finally:
                with _sse_queues_lock:
                    try:
                        _sse_queues.remove(q)
                    except ValueError:
                        pass
            return

        self.send_response(404)
        _cors_headers(self)
        self.end_headers()

    def do_POST(self):
        global _server_process
        path = self.path.split("?")[0]

        try:
            self._handle_post(path)
        except Exception as exc:
            import traceback
            traceback.print_exc()
            try:
                _send_json(self, {"ok": False, "error": str(exc)}, status=500)
            except Exception:
                pass

    def _handle_post(self, path: str):
        global _server_process

        if path == "/api/save-config":
            body = _read_body(self)
            db      = body.get("db", {})
            options = body.get("options", {})
            admin   = body.get("admin", {})

            (INSTALL_DIR / "bin").mkdir(parents=True, exist_ok=True)

            def _write(filename, data):
                p = INSTALL_DIR / filename
                # If the file is owned by root (644), unlink it first —
                # the directory has group-write (775), so this succeeds.
                try:
                    p.unlink()
                except Exception:
                    pass
                p.write_text(json.dumps(data, indent=2, ensure_ascii=False), encoding="utf-8")
                try:
                    p.chmod(0o666)
                except Exception:
                    pass

            _write("db_config.json", {
                "host":     db.get("host", "localhost"),
                "port":     int(db.get("port", 5432)),
                "dbname":   db.get("dbname", "corporate_system"),
                "user":     db.get("user", "pulse"),
                "password": db.get("password", ""),
            })

            storage_root = options.get("storage_root", str(INSTALL_DIR / "storage"))
            _write("web_config.json", {
                "port":         int(options.get("port", 50501)),
                "storage_root": storage_root,
            })

            _write("grpc_config.json", {
                "messenger_grpc_address":    "localhost:50502",
                "mail_grpc_address":         "localhost:50503",
                "file_manager_grpc_address": "localhost:50504",
                "board_grpc_address":        "localhost:50505",
                "calendar_grpc_address":     "localhost:50506",
                "telemost_grpc_address":     "localhost:50507",
            })

            employees_list = body.get("employees", [])
            departments_list = body.get("departments", [])
            chats_list = body.get("chats", [])

            _write("install_config.json", {
                "admin": {
                    "name":     admin.get("name", "Администратор"),
                    "email":    admin.get("email", "admin@pulse.local"),
                    "password": admin.get("password", ""),
                },
                "employees": [
                    {
                        "fullName":          e.get("fullName", ""),
                        "email":             e.get("email", ""),
                        "position":          e.get("position", "Сотрудник"),
                        "password_hash":     e.get("password", ""),
                        "status":            e.get("status", "работает"),
                        "accessibleFolders": [],
                    }
                    for e in employees_list
                ],
                "departments": [
                    {
                        "name":        d.get("name", ""),
                        "description": d.get("description", ""),
                        "head":        d.get("head", ""),
                        "members":     d.get("members", []),
                    }
                    for d in departments_list
                ],
                "chats": [
                    {
                        "name":         c.get("name", ""),
                        "participants": c.get("participants", []),
                    }
                    for c in chats_list
                ],
            })

            db_user = db.get("user", "pulse")
            db_pass = db.get("password", "")
            db_name = db.get("dbname", "corporate_system")
            db_port = db.get("port", 5432)
            http_port = int(options.get("port", 50501))
            domain = options.get("domain", "").strip()
            https_enabled = bool(options.get("https", False))

            # db_config.json for the server container uses pulse_postgres
            # (Docker internal network hostname), not localhost.
            _write("db_config.json", {
                "host":     POSTGRES_CONTAINER,
                "port":     5432,
                "dbname":   db_name,
                "user":     db_user,
                "password": db_pass,
            })

            # Save nginx config for later steps
            try:
                NGINX_CONFIG_FILE.unlink()
            except Exception:
                pass
            NGINX_CONFIG_FILE.write_text(
                json.dumps({"enabled": https_enabled, "domain": domain}, indent=2),
                encoding="utf-8",
            )
            try:
                NGINX_CONFIG_FILE.chmod(0o666)
            except Exception:
                pass

            # Write nginx.conf if HTTPS is enabled
            if https_enabled:
                nginx_conf = INSTALL_DIR / "nginx.conf"
                try:
                    nginx_conf.unlink()
                except Exception:
                    pass
                nginx_conf.write_text(_generate_nginx_conf(domain), encoding="utf-8")
                try:
                    nginx_conf.chmod(0o644)
                except Exception:
                    pass

            # Write client_config.json so the server reports the correct API base URL
            if https_enabled and domain:
                api_base = f"https://{domain}/api/v1"
            elif domain:
                api_base = f"http://{domain}:{http_port}/api/v1"
            else:
                api_base = ""
            client_cfg = INSTALL_DIR / "client_config.json"
            try:
                client_cfg.unlink()
            except Exception:
                pass
            client_cfg.write_text(
                json.dumps({"api_base": api_base}, indent=2),
                encoding="utf-8",
            )
            try:
                client_cfg.chmod(0o666)
            except Exception:
                pass

            # Build server ports block: expose 50501 only when nginx is not handling it
            server_ports = (
                "      - \"50502:50502\"\n"
                "      - \"50503:50503\"\n"
                "      - \"50504:50504\"\n"
                "      - \"50505:50505\"\n"
                "      - \"50506:50506\"\n"
            )
            if not https_enabled:
                server_ports = f"      - \"{http_port}:50501\"\n" + server_ports

            nginx_service = ""
            if https_enabled:
                nginx_service = (
                    f"  nginx:\n    image: nginx:alpine\n"
                    f"    container_name: {NGINX_CONTAINER}\n"
                    "    ports:\n"
                    "      - \"80:80\"\n"
                    "      - \"443:443\"\n"
                    "    volumes:\n"
                    "      - ./nginx.conf:/etc/nginx/conf.d/pulse.conf:ro\n"
                    "      - ./certs:/etc/nginx/certs:ro\n"
                    "    depends_on:\n"
                    "      - server\n"
                    "    networks:\n      - pulse-network\n"
                    "    restart: unless-stopped\n"
                )

            compose = (
                "version: '3.8'\nservices:\n"
                "  postgres:\n    image: postgres:15-alpine\n"
                f"    container_name: {POSTGRES_CONTAINER}\n"
                "    environment:\n"
                f"      POSTGRES_PASSWORD: {db_pass}\n"
                f"      POSTGRES_USER: {db_user}\n"
                f"      POSTGRES_DB: {db_name}\n"
                f"    ports:\n      - \"{db_port}:5432\"\n"
                "    volumes:\n      - ./pgdata:/var/lib/postgresql/data\n"
                "    networks:\n      - pulse-network\n"
                "    restart: unless-stopped\n    healthcheck:\n"
                f"      test: [\"CMD-SHELL\", \"pg_isready -U {db_user}\"]\n"
                "      interval: 5s\n      timeout: 5s\n      retries: 10\n"
                f"  server:\n    image: {SERVER_IMAGE}\n"
                f"    container_name: {SERVER_CONTAINER}\n"
                f"    ports:\n"
                + server_ports +
                "    environment:\n"
                f"      PULSE_CONTAINER_NAME: {SERVER_CONTAINER}\n"
                "    volumes:\n"
                "      - ./db_config.json:/opt/pulse/db_config.json:ro\n"
                "      - ./web_config.json:/opt/pulse/web_config.json:ro\n"
                "      - ./grpc_config.json:/opt/pulse/grpc_config.json:ro\n"
                "      - ./client_config.json:/opt/pulse/bin/client_config.json:ro\n"
                "      - ./storage:/opt/pulse/storage\n"
                "      - /var/run/docker.sock:/var/run/docker.sock\n"
                "    command: [\"./bin/server\", \"--start\"]\n"
                "    depends_on:\n"
                "      postgres:\n"
                "        condition: service_healthy\n"
                "    networks:\n      - pulse-network\n"
                "    restart: unless-stopped\n"
                + nginx_service +
                "networks:\n  pulse-network:\n    driver: bridge\n"
            )
            dc = INSTALL_DIR / "docker-compose.yml"
            try:
                dc.unlink()
            except Exception:
                pass
            dc.write_text(compose, encoding="utf-8")
            try:
                dc.chmod(0o666)
            except Exception:
                pass

            for sub in ["Общее", "Вложения"]:
                try:
                    (Path(storage_root) / sub).mkdir(parents=True, exist_ok=True)
                except Exception:
                    pass

            _send_json(self, {"ok": True})
            return

        if path == "/api/server/build":
            def _do_build():
                _task_build_server_image()
            threading.Thread(target=_do_build, daemon=True).start()
            _send_json(self, {"ok": True})
            return

        if path == "/api/install-deps":
            threading.Thread(target=_task_install_deps, daemon=True).start()
            _send_json(self, {"ok": True})
            return

        if path in ("/api/docker/start", "/api/docker/retry"):
            _install_phase["v"] = ""
            threading.Thread(target=_task_docker_start, daemon=True).start()
            _send_json(self, {"ok": True})
            return

        if path in ("/api/db/init", "/api/db/retry"):
            db_cfg_path = INSTALL_DIR / "db_config.json"
            db = {}
            if db_cfg_path.exists():
                try:
                    db = json.loads(db_cfg_path.read_text())
                except Exception:
                    pass
            threading.Thread(target=_task_db_init, args=(db,), daemon=True).start()
            _send_json(self, {"ok": True})
            return

        if path == "/api/server/start":
            def _do_start():
                dc_file = INSTALL_DIR / "docker-compose.yml"
                if not dc_file.exists():
                    _log("docker-compose.yml не найден. Сначала сохраните конфигурацию.", "error")
                    return
                # Build image if not yet built
                r = subprocess.run(
                    ["docker", "image", "inspect", SERVER_IMAGE],
                    capture_output=True,
                )
                if r.returncode != 0:
                    if not _task_build_server_image():
                        return
                cc = _compose_cmd()
                if cc is None:
                    _log("Docker Compose не найден.", "error")
                    return
                cmd = cc + ["-f", str(dc_file), "up", "-d", "server"]
                _log(f"Запуск сервера: {' '.join(cmd)}", "info")
                proc = subprocess.Popen(
                    cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                    cwd=str(INSTALL_DIR),
                )
                for line in proc.stdout:
                    line = line.rstrip()
                    if line:
                        _log(line, "info")
                proc.wait()
                if proc.returncode == 0:
                    _log("✓ Сервер запущен в Docker.", "success")
                else:
                    _log(f"Ошибка запуска сервера (код {proc.returncode})", "error")
            threading.Thread(target=_do_start, daemon=True).start()
            _send_json(self, {"ok": True})
            return

        if path == "/api/server/stop":
            def _do_stop():
                dc_file = INSTALL_DIR / "docker-compose.yml"
                cc = _compose_cmd()
                if cc and dc_file.exists():
                    subprocess.run(
                        cc + ["-f", str(dc_file), "stop", "server"],
                        capture_output=True, cwd=str(INSTALL_DIR),
                    )
            threading.Thread(target=_do_stop, daemon=True).start()
            _send_json(self, {"ok": True, "stopped": True})
            return

        if path == "/api/server/restart":
            _send_json(self, {"ok": True})

            def _do_restart():
                dc_file = INSTALL_DIR / "docker-compose.yml"
                cc = _compose_cmd()
                if cc is None or not dc_file.exists():
                    return
                subprocess.run(
                    cc + ["-f", str(dc_file), "restart", "server"],
                    capture_output=True, cwd=str(INSTALL_DIR),
                )

            threading.Thread(target=_do_restart, daemon=True).start()
            return

        if path == "/api/update/apply":
            if not _require_admin(self):
                return
            if _update_in_progress["v"]:
                _send_json(self, {"ok": False, "error": "Обновление уже выполняется"})
                return
            body = _read_body(self)
            package = (body.get("package") or "").strip() or None
            threading.Thread(target=_run_update, args=(package,), daemon=True).start()
            _send_json(self, {"ok": True})
            return

        if path == "/api/crm/config":
            if not _require_admin(self):
                return
            cfg = _save_crm_config(_read_body(self))
            _send_json(self, {"ok": True, "provider": cfg.get("provider")})
            return

        if path == "/api/crm/test":
            if not _require_admin(self):
                return
            _send_json(self, _test_crm_config())
            return

        if path == "/api/backup/config":
            if not _require_admin(self):
                return
            body = _read_body(self)
            cfg  = _load_backup_config()
            cfg.update({k: body[k] for k in body if k in
                        ("enabled", "frequency", "time", "day_of_week", "folder", "keep_count")})
            # Нормализуем папку: подрезаем пробелы и переходим к дефолту,
            # если пользователь оставил поле пустым. Иначе планировщик
            # попытается записать дамп в CWD сервера, что неочевидно.
            raw_folder = (cfg.get("folder") or "").strip()
            cfg["folder"] = raw_folder or str(BACKUP_DEFAULT_DIR)
            _save_backup_config(cfg)
            _send_json(self, {"ok": True, "folder": cfg["folder"]})
            return

        if path == "/api/backup/run":
            if not _require_admin(self):
                return
            def _do_bk():
                global _last_backup_at
                _last_backup_at = time.time()
                res = _run_backup()
                _log(f"Резервная копия: {res}", "success" if res.get("ok") else "error")
            threading.Thread(target=_do_bk, daemon=True).start()
            _send_json(self, {"ok": True})
            return

        self.send_response(404)
        _cors_headers(self)
        self.end_headers()


# ── ThreadingHTTPServer ────────────────────────────────────────────────────────

class ThreadingHTTPServer(http.server.ThreadingHTTPServer):
    pass


# ── Terminal setup ────────────────────────────────────────────────────────────

def _tprint(msg: str, level: str = ""):
    """Print to terminal with colour."""
    GREEN  = "\033[92m"
    RED    = "\033[91m"
    YELLOW = "\033[93m"
    RESET  = "\033[0m"
    prefix = {"s": GREEN + "  ✓ ", "e": RED + "  ✗ ", "w": YELLOW + "  ! "}.get(level, "  ")
    print(prefix + msg + RESET)


def _ask(prompt: str, default: str = "") -> str:
    hint = f" [{default}]" if default else ""
    try:
        val = input(f"  {prompt}{hint}: ").strip()
    except (EOFError, KeyboardInterrupt):
        print()
        sys.exit(0)
    return val or default


def _ask_password(prompt: str) -> str:
    import getpass
    try:
        return getpass.getpass(f"  {prompt}: ").strip()
    except (EOFError, KeyboardInterrupt):
        print()
        sys.exit(0)


def _terminal_setup():
    """Fully interactive terminal installation — no browser required."""

    W = "\033[97m"; B = "\033[94m"; RESET = "\033[0m"
    print()
    print(W + "╔══════════════════════════════════════════════════════════╗")
    print(     "║       Pulse Corporate System — Установка (терминал)      ║")
    print(     "╚══════════════════════════════════════════════════════════╝" + RESET)
    print()

    # Override _log so background tasks print to stdout
    import builtins
    _orig_broadcast = globals()["_broadcast"]
    def _terminal_broadcast(event: dict):
        if "message" in event:
            lvl = {"success": "s", "error": "e", "warning": "w"}.get(event.get("level", ""), "")
            _tprint(event["message"], lvl)
    globals()["_broadcast"] = _terminal_broadcast

    # ── [1] База данных ───────────────────────────────────────────────────────
    print(B + "─── База данных ───────────────────────────────────────────" + RESET)
    db_user = _ask("Пользователь PostgreSQL", "pulse")
    db_pass = _ask_password("Пароль")
    db_name = _ask("Имя базы данных", "corporate_system")
    db_port = int(_ask("Порт PostgreSQL", "5432"))

    # ── [2] Сервер ────────────────────────────────────────────────────────────
    print()
    print(B + "─── Сервер ────────────────────────────────────────────────" + RESET)
    http_port  = int(_ask("HTTP порт", "50501"))
    domain     = _ask("Домен (оставьте пустым если нет)", "")
    https_on   = (domain != "") and _ask("Включить HTTPS?", "нет").lower() in ("да", "y", "yes", "д")
    storage    = _ask("Путь для хранилища файлов", str(INSTALL_DIR / "storage"))

    # ── [3] Администратор ────────────────────────────────────────────────────
    print()
    print(B + "─── Учётная запись администратора ─────────────────────────" + RESET)
    adm_name  = _ask("Имя", "Администратор")
    adm_email = _ask("Email", "admin@pulse.local")
    adm_pass  = _ask_password("Пароль")

    # ── [4] Подтверждение ────────────────────────────────────────────────────
    print()
    print("  Параметры установки:")
    print(f"    БД:      {db_user}@localhost:{db_port}/{db_name}")
    print(f"    Сервер:  порт {http_port}" + (f", домен {domain}" if domain else ""))
    print(f"    Админ:   {adm_name} <{adm_email}>")
    print()
    confirm = _ask("Начать установку?", "да")
    if confirm.lower() not in ("да", "y", "yes", "д", ""):
        print("  Установка отменена.")
        return

    # ── Сохранение конфигов ──────────────────────────────────────────────────
    print()
    print(B + "─── Сохранение конфигурации ───────────────────────────────" + RESET)

    def _write(filename, data):
        p = INSTALL_DIR / filename
        try: p.unlink()
        except Exception: pass
        p.write_text(json.dumps(data, indent=2, ensure_ascii=False))
        try: p.chmod(0o666)
        except Exception: pass

    _write("db_config.json", {
        "host": POSTGRES_CONTAINER, "port": 5432,
        "dbname": db_name, "user": db_user, "password": db_pass,
    })
    _write("web_config.json", {"port": http_port, "storage_root": storage})
    _write("grpc_config.json", {
        "messenger_grpc_address":    "localhost:50502",
        "mail_grpc_address":         "localhost:50503",
        "file_manager_grpc_address": "localhost:50504",
        "board_grpc_address":        "localhost:50505",
        "telemost_grpc_address":     "localhost:50507",
        "calendar_grpc_address":     "localhost:50506",
    })
    _write("install_config.json", {
        "admin": {"name": adm_name, "email": adm_email, "password": adm_pass},
        "employees": [], "departments": [], "chats": [],
    })
    if https_on and domain:
        api_base = f"https://{domain}/api/v1"
    elif domain:
        api_base = f"http://{domain}:{http_port}/api/v1"
    else:
        api_base = ""
    _write("client_config.json", {"api_base": api_base})

    # Build docker-compose.yml
    server_ports = (
        f'      - "{http_port}:50501"\n'
        '      - "50502:50502"\n      - "50503:50503"\n'
        '      - "50504:50504"\n      - "50505:50505"\n      - "50506:50506"\n'
    )
    compose = (
        "version: '3.8'\nservices:\n"
        "  postgres:\n    image: postgres:15-alpine\n"
        f"    container_name: {POSTGRES_CONTAINER}\n"
        "    environment:\n"
        f"      POSTGRES_PASSWORD: {db_pass}\n"
        f"      POSTGRES_USER: {db_user}\n"
        f"      POSTGRES_DB: {db_name}\n"
        f"    ports:\n      - \"{db_port}:5432\"\n"
        "    volumes:\n      - ./pgdata:/var/lib/postgresql/data\n"
        "    networks:\n      - pulse-network\n"
        "    restart: unless-stopped\n    healthcheck:\n"
        f"      test: [\"CMD-SHELL\", \"pg_isready -U {db_user}\"]\n"
        "      interval: 5s\n      timeout: 5s\n      retries: 10\n"
        f"  server:\n    image: {SERVER_IMAGE}\n"
        f"    container_name: {SERVER_CONTAINER}\n"
        f"    ports:\n" + server_ports +
        "    environment:\n"
        f"      PULSE_CONTAINER_NAME: {SERVER_CONTAINER}\n"
        "    volumes:\n"
        "      - ./db_config.json:/opt/pulse/db_config.json:ro\n"
        "      - ./web_config.json:/opt/pulse/web_config.json:ro\n"
        "      - ./grpc_config.json:/opt/pulse/grpc_config.json:ro\n"
        "      - ./client_config.json:/opt/pulse/bin/client_config.json:ro\n"
        "      - ./storage:/opt/pulse/storage\n"
        "      - /var/run/docker.sock:/var/run/docker.sock\n"
        "    depends_on:\n      postgres:\n        condition: service_healthy\n"
        "    networks:\n      - pulse-network\n"
        "    restart: unless-stopped\n"
        "networks:\n  pulse-network:\n    driver: bridge\n"
    )
    dc = INSTALL_DIR / "docker-compose.yml"
    try: dc.unlink()
    except Exception: pass
    dc.write_text(compose)
    try: dc.chmod(0o666)
    except Exception: pass

    for sub in ["Общее", "Вложения"]:
        try: (Path(storage) / sub).mkdir(parents=True, exist_ok=True)
        except Exception: pass

    _tprint("Конфигурация сохранена.", "s")

    # ── Docker — запуск PostgreSQL ────────────────────────────────────────────
    print()
    print(B + "─── Запуск базы данных ────────────────────────────────────" + RESET)
    _task_docker_start()
    if _install_phase["v"] == "docker_error":
        _tprint("Не удалось запустить PostgreSQL. Установка прервана.", "e")
        globals()["_broadcast"] = _orig_broadcast
        return

    # ── Docker образ сервера ─────────────────────────────────────────────────
    print()
    print(B + "─── Сборка образа сервера ─────────────────────────────────" + RESET)
    ri = subprocess.run(["docker", "image", "inspect", SERVER_IMAGE], capture_output=True)
    if ri.returncode != 0:
        if not _task_build_server_image():
            _tprint("Сборка образа не удалась. Установка прервана.", "e")
            globals()["_broadcast"] = _orig_broadcast
            return

    # ── Инициализация БД ─────────────────────────────────────────────────────
    print()
    print(B + "─── Инициализация базы данных ─────────────────────────────" + RESET)
    db_cfg = {"host": POSTGRES_CONTAINER, "port": 5432,
              "dbname": db_name, "user": db_user, "password": db_pass}
    _task_db_init(db_cfg)
    if _install_phase["v"] == "db_error":
        _tprint("Ошибка инициализации БД.", "e")
        globals()["_broadcast"] = _orig_broadcast
        return

    # Restore broadcast
    globals()["_broadcast"] = _orig_broadcast

    # ── Пост-установка ────────────────────────────────────────────────────────
    SETUP_DONE_FILE.touch()

    print()
    print(W + "╔══════════════════════════════════════════════════════════╗")
    print(     "║             Установка успешно завершена!                 ║")
    print(     "╚══════════════════════════════════════════════════════════╝" + RESET)
    if domain and https_on:
        url = f"https://{domain}"
    elif domain:
        url = f"http://{domain}:{http_port}"
    else:
        ip_hint = ""
        try:
            import socket as _s
            ip_hint = _s.gethostbyname(_s.gethostname())
        except Exception:
            pass
        url = f"http://{ip_hint or 'YOUR_SERVER_IP'}:{http_port}"
    print()
    print(f"  Приложение:         {url}")
    print(f"  Панель администр.:  {url}/admin")
    print()
    print("  Управление:")
    print(f"    Запустить:   docker compose -f {INSTALL_DIR}/docker-compose.yml up -d")
    print(f"    Остановить:  docker compose -f {INSTALL_DIR}/docker-compose.yml down")
    print(f"    Логи:        docker logs {SERVER_CONTAINER} -f")
    print()


# ── Main ──────────────────────────────────────────────────────────────────────

def _browser_mode():
    threading.Thread(target=_backup_scheduler, daemon=True).start()

    # Адрес привязки. По умолчанию 0.0.0.0 — мастер установки должен быть
    # доступен удалённо. Постоянный сервис управления (pulse-manage.service)
    # выставляет PULSE_MANAGE_BIND=127.0.0.1: наружу его проксирует nginx
    # (location /manage/), а сам порт 50500 закрыт.
    bind_host = os.environ.get("PULSE_MANAGE_BIND", "0.0.0.0")
    server = ThreadingHTTPServer((bind_host, SETUP_PORT), SetupHandler)

    cert_file = CERTS_DIR / "server.crt"
    key_file  = CERTS_DIR / "server.key"
    if cert_file.exists() and key_file.exists():
        import ssl as _ssl
        ctx = _ssl.SSLContext(_ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(str(cert_file), str(key_file))
        server.socket = ctx.wrap_socket(server.socket, server_side=True)
        proto = "https"
    else:
        proto = "http"

    url = f"{proto}://localhost:{SETUP_PORT}"
    print(f"[Pulse Setup] Панель настройки запущена: {url}")
    print(f"[Pulse Setup] Директория установки: {INSTALL_DIR}")
    print("[Pulse Setup] Нажмите Ctrl+C для остановки.")

    def _open_browser():
        time.sleep(0.8)
        webbrowser.open(url)

    # Не открываем браузер, если запущены как постоянный сервис (headless).
    if "PULSE_MANAGE_BIND" not in os.environ:
        threading.Thread(target=_open_browser, daemon=True).start()

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n[Pulse Setup] Остановлен.")
        server.shutdown()


def main():
    args = sys.argv[1:]
    force_terminal = "--terminal" in args or "-t" in args
    force_browser  = "--browser"  in args or "-b" in args

    if force_terminal:
        _terminal_setup()
        return

    if force_browser:
        _browser_mode()
        return

    # Auto-detect: no DISPLAY and not Windows → ask
    has_display = bool(
        os.environ.get("DISPLAY") or
        os.environ.get("WAYLAND_DISPLAY") or
        platform.system() == "Windows"
    )
    if not has_display:
        print()
        print("Дисплей не обнаружен. Выберите режим установки:")
        print("  [1] Браузер  — запустить HTTP-сервер на порту 50500")
        print("                 (откройте в браузере на любом устройстве)")
        print("  [2] Терминал — интерактивная установка прямо здесь")
        print()
        try:
            choice = input("Ваш выбор [1/2, по умолчанию 2]: ").strip()
        except (EOFError, KeyboardInterrupt):
            print()
            choice = "2"
        if choice == "1":
            _browser_mode()
        else:
            _terminal_setup()
    else:
        _browser_mode()


if __name__ == "__main__":
    main()
