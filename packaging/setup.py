#!/usr/bin/env python3
"""
Pulse Server Setup — HTTP control panel backend.
Runs on port 50500. No pip dependencies (stdlib only).
"""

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

# ── Global state ──────────────────────────────────────────────────────────────

_server_process: subprocess.Popen | None = None
_sse_queues: list[queue.Queue] = []
_sse_queues_lock = threading.Lock()
# Phase tracks install progress so polling can recover from missed SSE events
# Values: "" | "docker_done" | "docker_error" | "db_done" | "db_error"
_install_phase: dict = {"v": ""}


# ── Helpers ───────────────────────────────────────────────────────────────────

def _read_http_port() -> int:
    cfg = INSTALL_DIR / "web_config.json"
    if cfg.exists():
        try:
            return int(json.loads(cfg.read_text())["port"])
        except Exception:
            pass
    return 50501


def _server_alive() -> bool:
    global _server_process
    if _server_process is not None and _server_process.poll() is None:
        return True
    if PID_FILE.exists():
        try:
            pid = int(PID_FILE.read_text().strip())
            os.kill(pid, 0)
            return True
        except (ValueError, OSError):
            pass
    return False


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
    for cmd in [["docker", "compose", "version"], ["docker-compose", "--version"]]:
        try:
            r = subprocess.run(cmd, capture_output=True, timeout=5)
            if r.returncode == 0:
                compose_cmd = cmd[:2]
                break
        except Exception:
            continue

    if compose_cmd is None:
        _log("Docker Compose не найден. Установите Docker Desktop или docker-compose.", "error")
        _broadcast({"type": "error", "message": "docker_not_found"})
        return

    dc_file = INSTALL_DIR / "docker-compose.yml"
    if not dc_file.exists():
        _log("docker-compose.yml не найден в директории установки.", "error")
        _broadcast({"type": "error", "message": "no_compose_file"})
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


def _task_db_init(db: dict):
    schema_path = INSTALL_DIR / "schema.sql"
    config_path = INSTALL_DIR / "install_config.json"

    # Step 1 — generate schema via server binary
    _log("Генерация схемы базы данных...", "info")
    def _fail(msg: str):
        _log(msg, "error")
        _install_phase["v"] = "db_error"
        _broadcast({"type": "DB_ERROR"})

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
        if not schema_path.exists():
            _fail(f"schema.sql не создан. Вывод: {result.stdout[:400]}")
            return
        _log(f"schema.sql создан ({schema_path.stat().st_size} байт)", "success")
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
    _log("Установка завершена успешно!", "success")
    _install_phase["v"] = "db_done"
    _broadcast({"type": "DB_DONE"})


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

        if path == "/api/events":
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
            compose = (
                "version: '3.8'\nservices:\n"
                "  postgres:\n    image: postgres:15-alpine\n"
                f"    container_name: {POSTGRES_CONTAINER}\n"
                "    environment:\n"
                f"      POSTGRES_PASSWORD: {db_pass}\n"
                f"      POSTGRES_USER: {db_user}\n"
                f"      POSTGRES_DB: {db_name}\n"
                f"    ports:\n      - \"{db_port}:5432\"\n"
                "    volumes:\n      - pgdata:/var/lib/postgresql/data\n"
                "    restart: unless-stopped\n    healthcheck:\n"
                f"      test: [\"CMD-SHELL\", \"pg_isready -U {db_user}\"]\n"
                "      interval: 5s\n      timeout: 5s\n      retries: 10\n"
                "volumes:\n  pgdata:\n"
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
            if not BINARY_PATH.exists():
                _send_json(self, {"ok": False, "error": f"Бинарник не найден: {BINARY_PATH}"})
                return
            try:
                log_fd = open(str(SERVER_LOG_FILE), "a")
                proc = subprocess.Popen(
                    [str(BINARY_PATH)],
                    stdin=subprocess.PIPE,
                    stdout=log_fd,
                    stderr=log_fd,
                    cwd=str(INSTALL_DIR),
                )
                proc.stdin.write(b"2\n")
                proc.stdin.flush()
                # Do NOT close stdin — server loops on cin and spin-locks if EOF
                _server_process = proc
                PID_FILE.write_text(str(proc.pid))
                _send_json(self, {"ok": True, "pid": proc.pid})
            except Exception as e:
                _send_json(self, {"ok": False, "error": str(e)})
            return

        if path == "/api/server/stop":
            stopped = False
            if _server_process is not None and _server_process.poll() is None:
                try:
                    _server_process.terminate()
                    stopped = True
                except Exception:
                    pass
            if PID_FILE.exists():
                try:
                    pid = int(PID_FILE.read_text().strip())
                    os.kill(pid, signal.SIGTERM)
                    stopped = True
                except Exception:
                    pass
                try:
                    PID_FILE.unlink()
                except Exception:
                    pass
            _server_process = None
            _send_json(self, {"ok": True, "stopped": stopped})
            return

        if path == "/api/server/restart":
            if not BINARY_PATH.exists():
                _send_json(self, {"ok": False, "error": f"Бинарник не найден: {BINARY_PATH}"})
                return
            _send_json(self, {"ok": True})

            def _do_restart():
                global _server_process
                if _server_process is not None and _server_process.poll() is None:
                    try:
                        _server_process.terminate()
                        _server_process.wait(timeout=5)
                    except Exception:
                        pass
                if PID_FILE.exists():
                    try:
                        os.kill(int(PID_FILE.read_text().strip()), signal.SIGTERM)
                    except Exception:
                        pass
                    try:
                        PID_FILE.unlink()
                    except Exception:
                        pass
                _server_process = None
                time.sleep(1)
                try:
                    log_fd = open(str(SERVER_LOG_FILE), "a")
                    proc = subprocess.Popen(
                        [str(BINARY_PATH)],
                        stdin=subprocess.PIPE,
                        stdout=log_fd,
                        stderr=log_fd,
                        cwd=str(INSTALL_DIR),
                    )
                    proc.stdin.write(b"2\n")
                    proc.stdin.flush()
                    # Do NOT close stdin — server spin-locks on EOF
                    _server_process = proc
                    PID_FILE.write_text(str(proc.pid))
                except Exception:
                    pass

            threading.Thread(target=_do_restart, daemon=True).start()
            return

        self.send_response(404)
        _cors_headers(self)
        self.end_headers()


# ── ThreadingHTTPServer ────────────────────────────────────────────────────────

class ThreadingHTTPServer(http.server.ThreadingHTTPServer):
    pass


# ── Main ──────────────────────────────────────────────────────────────────────

def main():
    if not BINARY_PATH.exists():
        print(f"[Pulse Setup] ВНИМАНИЕ: серверный бинарник не найден: {BINARY_PATH}")
        print("[Pulse Setup] Убедитесь, что bin/server существует перед инициализацией БД.")

    server = ThreadingHTTPServer(("127.0.0.1", SETUP_PORT), SetupHandler)
    url = f"http://localhost:{SETUP_PORT}"
    print(f"[Pulse Setup] Панель настройки запущена: {url}")
    print(f"[Pulse Setup] Директория установки: {INSTALL_DIR}")
    print("[Pulse Setup] Нажмите Ctrl+C для остановки.")

    def _open_browser():
        time.sleep(0.8)
        webbrowser.open(url)

    threading.Thread(target=_open_browser, daemon=True).start()

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n[Pulse Setup] Остановлен.")
        server.shutdown()


if __name__ == "__main__":
    main()
