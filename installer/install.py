#!/usr/bin/env python3
"""
Pulse Server Installer
Wizard installer for Pulse corporate system server.
Supports: Ubuntu 20.04+, Astra Linux, Windows 10/11 (Docker mode).
"""

# ─── Bootstrap: ensure tkinter is available before any import ─────────────────

import subprocess
import sys


def _ensure_tkinter():
    try:
        import tkinter  # noqa: F401
    except ImportError:
        print("[Pulse Installer] Установка python3-tk...")
        result = subprocess.run(["sudo", "apt-get", "install", "-y", "python3-tk"])
        if result.returncode != 0:
            print("[ОШИБКА] Не удалось установить python3-tk.")
            print("  Выполните вручную: sudo apt install python3-tk")
            sys.exit(1)
        print("[Pulse Installer] Перезапуск...")
        subprocess.run([sys.executable] + sys.argv)
        sys.exit(0)


_ensure_tkinter()

# ─── Imports ──────────────────────────────────────────────────────────────────

import json
import math
import os
import platform
import threading
import time
import tkinter as tk
import tkinter.font as tkfont
import webbrowser
from pathlib import Path
from tkinter import filedialog, messagebox

# ─── Design system (matches Pulse client App.vue variables) ───────────────────

COLOR_BG           = "#f0f4f8"
COLOR_SURFACE      = "#ffffff"
COLOR_SURFACE_ALT  = "#e8f1f8"
COLOR_BORDER       = "#c3d9ed"
COLOR_ACCENT       = "#0284c7"
COLOR_ACCENT_HOVER = "#0369a1"
COLOR_ACCENT_GLOW  = "#dbeafe"
COLOR_ACCENT_LIGHT = "#38bdf8"
COLOR_TEXT         = "#0f1f2e"
COLOR_TEXT_MUTED   = "#5a7a96"
COLOR_SIDEBAR      = "#0f172a"
COLOR_DANGER       = "#dc2626"
COLOR_SUCCESS      = "#16a34a"
COLOR_WARNING_BG   = "#fffbeb"
COLOR_WARNING_TEXT = "#92400e"
COLOR_LOG_BG       = "#0f172a"
COLOR_LOG_TEXT     = "#dce8f5"
COLOR_LOG_MUTED    = "#475569"

FONT = "Segoe UI" if platform.system() == "Windows" else "DejaVu Sans"
MONO = "Consolas" if platform.system() == "Windows" else "DejaVu Sans Mono"

BTN_RADIUS = 18  # button corner radius

# ─── Constants ────────────────────────────────────────────────────────────────

APP_NAME           = "Pulse"
ADMIN_PANEL_URL    = "http://localhost:50501/admin"
SHORTCUT_NAME      = "Pulse — Панель администратора"

WINDOW_WIDTH      = 980
WINDOW_HEIGHT     = 760
WINDOW_MIN_WIDTH  = 780
WINDOW_MIN_HEIGHT = 600
LOG_STRIP_HEIGHT  = 120

DEFAULT_DB_USER              = "pulse"
DEFAULT_DB_NAME              = "corporate_system"
DEFAULT_DB_PORT              = "5432"
DEFAULT_HTTP_PORT            = "50501"
DEFAULT_EMPLOYEE_POSITION    = "Системный администратор"
DEFAULT_DEPARTMENT_NAME      = "Администрация"
DEFAULT_DEPARTMENT_DESCRIPTION = "Административный отдел"
DEFAULT_VCPKG_PATH           = str(Path.home() / "vcpkg")

POSTGRES_CONTAINER_NAME       = "pulse_postgres"
POSTGRES_STARTUP_WAIT_SECONDS = 8

GRPC_MESSENGER_ADDRESS    = "localhost:50502"
GRPC_MAIL_ADDRESS         = "localhost:50503"
GRPC_FILE_MANAGER_ADDRESS = "localhost:50504"
GRPC_BOARD_ADDRESS        = "localhost:50505"
GRPC_CALENDAR_ADDRESS     = "localhost:50506"

TOTAL_INSTALL_STEPS = 7

# ─── Path utilities ───────────────────────────────────────────────────────────

def get_installer_directory() -> Path:
    return Path(__file__).parent.resolve()

def get_project_root() -> Path:
    return get_installer_directory().parent

def get_build_bin_directory() -> Path:
    return get_project_root() / "build" / "bin"

def get_server_binary_path() -> Path:
    suffix = ".exe" if platform.system() == "Windows" else ""
    return get_build_bin_directory() / f"server{suffix}"

def get_current_platform() -> str:
    s = platform.system().lower()
    return "windows" if s == "windows" else "linux"

def is_command_available(command: str) -> bool:
    probe = "where" if get_current_platform() == "windows" else "which"
    try:
        return subprocess.run([probe, command], capture_output=True, timeout=5).returncode == 0
    except (FileNotFoundError, subprocess.TimeoutExpired):
        return False

def is_docker_installed() -> bool:
    try:
        return subprocess.run(["docker", "--version"], capture_output=True, timeout=5).returncode == 0
    except (FileNotFoundError, subprocess.TimeoutExpired):
        return False

def is_docker_compose_available() -> bool:
    for cmd in [["docker", "compose", "version"], ["docker-compose", "--version"]]:
        try:
            if subprocess.run(cmd, capture_output=True, timeout=5).returncode == 0:
                return True
        except (FileNotFoundError, subprocess.TimeoutExpired):
            continue
    return False

def get_cpu_count() -> int:
    return os.cpu_count() or 1

def run_docker_compose(args: list, working_directory: Path, log_callback=None) -> int:
    for compose_cmd in [["docker", "compose"], ["docker-compose"]]:
        try:
            process = subprocess.Popen(
                compose_cmd + args,
                cwd=str(working_directory),
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
            )
            if log_callback is not None:
                for line in process.stdout:
                    log_callback(line.rstrip())
            process.wait()
            return process.returncode
        except FileNotFoundError:
            continue
    return 1

def create_linux_desktop_shortcut(url: str, name: str) -> bool:
    content = (
        "[Desktop Entry]\nVersion=1.0\n"
        f"Name={name}\nComment=Открыть панель администратора Pulse\n"
        f"Exec=xdg-open {url}\nIcon=preferences-system\n"
        "Terminal=false\nType=Application\nCategories=Network;\n"
    )
    placed = False
    for d in [Path.home() / "Desktop", Path.home() / "Рабочий стол"]:
        if d.exists():
            p = d / f"{name}.desktop"
            p.write_text(content, encoding="utf-8")
            p.chmod(0o755)
            placed = True
            break
    apps = Path.home() / ".local" / "share" / "applications"
    apps.mkdir(parents=True, exist_ok=True)
    ap = apps / f"{name}.desktop"
    ap.write_text(content, encoding="utf-8")
    ap.chmod(0o755)
    return placed

def create_windows_desktop_shortcut(url: str, name: str) -> bool:
    try:
        p = Path.home() / "Desktop" / f"{name}.url"
        p.write_text(f"[InternetShortcut]\nURL={url}\n", encoding="utf-8")
        return True
    except OSError:
        result = subprocess.run(
            ["powershell", "-Command",
             f"$d=[Environment]::GetFolderPath('Desktop');"
             f"Set-Content \"$d\\{name}.url\" \"[InternetShortcut]`nURL={url}\""],
            capture_output=True,
        )
        return result.returncode == 0

# ─── RoundedButton ────────────────────────────────────────────────────────────

class RoundedButton(tk.Canvas):
    """Canvas-based button with rounded corners, matching Pulse design."""

    def __init__(self, parent, text, command=None, *,
                 radius=BTN_RADIUS, padx=28, pady=12,
                 color=COLOR_ACCENT, hover=COLOR_ACCENT_HOVER,
                 fg="#ffffff", font_size=10, font_weight="bold",
                 secondary=False, danger=False):

        if secondary:
            color = COLOR_SURFACE
            hover = COLOR_SURFACE_ALT
            fg    = COLOR_TEXT
        elif danger:
            color = "#fee2e2"
            hover = "#fecaca"
            fg    = COLOR_DANGER

        self._r        = radius
        self._color    = color
        self._hover    = hover
        self._fg       = fg
        self._text     = text
        self._cmd      = command
        self._enabled  = True
        self._font_spec = (FONT, font_size, font_weight)

        _f  = tkfont.Font(family=FONT, size=font_size, weight=font_weight)
        tw  = int(_f.measure(text))
        th  = int(_f.metrics("linespace"))
        self._bw = tw + padx * 2
        self._bh = th + pady * 2

        try:
            pbg = parent.cget("bg")
        except Exception:
            pbg = COLOR_BG

        super().__init__(parent, width=self._bw, height=self._bh,
                         highlightthickness=0, bd=0, bg=pbg)
        self._render(color)

        self.bind("<Enter>",    lambda _: self._on_enter())
        self.bind("<Leave>",    lambda _: self._on_leave())
        self.bind("<Button-1>", lambda _: self._on_click())
        tk.Canvas.configure(self, cursor="hand2")

    # ── Drawing ──────────────────────────────────────────────────────────────

    def _render(self, fill: str):
        self.delete("all")
        r, w, h = self._r, self._bw, self._bh
        r = min(r, w // 2, h // 2)

        for x1, y1, x2, y2, start in [
            (0,      0,      2*r,   2*r,   90),
            (w-2*r,  0,      w,     2*r,   0),
            (0,      h-2*r,  2*r,   h,     180),
            (w-2*r,  h-2*r,  w,     h,     270),
        ]:
            self.create_arc(x1, y1, x2, y2, start=start, extent=90,
                            fill=fill, outline=fill)
        self.create_rectangle(r,  0, w-r, h,   fill=fill, outline=fill)
        self.create_rectangle(0,  r, w,   h-r, fill=fill, outline=fill)
        self.create_text(w // 2, h // 2, text=self._text,
                         fill=self._fg, font=self._font_spec, anchor="center")

    # ── Events ───────────────────────────────────────────────────────────────

    def _on_enter(self):
        if self._enabled:
            self._render(self._hover)

    def _on_leave(self):
        self._render(self._color if self._enabled else "#94a3b8")

    def _on_click(self):
        if self._enabled and self._cmd:
            self._cmd()

    # ── Config (compatible with tk.Button API) ────────────────────────────────

    def config(self, **kw):
        state   = kw.pop("state",   None)
        text    = kw.pop("text",    None)
        command = kw.pop("command", None)

        if state is not None:
            self._enabled = (state == "normal")
        if text is not None:
            self._text = text
        if command is not None:
            self._cmd = command

        if state is not None or text is not None:
            fill = self._color if self._enabled else "#94a3b8"
            self._render(fill)
            tk.Canvas.configure(self, cursor="hand2" if self._enabled else "arrow")

        if kw:
            tk.Canvas.configure(self, **kw)

    configure = config  # tk alias

# ─── Widget helpers ───────────────────────────────────────────────────────────

def make_entry(parent, textvariable: tk.StringVar, show: str = "", width: int = 30) -> tk.Entry:
    return tk.Entry(
        parent,
        textvariable=textvariable,
        show=show,
        width=width,
        bg=COLOR_SURFACE,
        fg=COLOR_TEXT,
        insertbackground=COLOR_ACCENT,
        relief="flat",
        font=(FONT, 10),
        highlightthickness=1,
        highlightbackground=COLOR_BORDER,
        highlightcolor=COLOR_ACCENT,
    )


def make_label(parent, text: str, size: int = 10, muted: bool = False,
               bold: bool = False, bg: str = COLOR_BG) -> tk.Label:
    return tk.Label(
        parent,
        text=text,
        font=(FONT, size, "bold" if bold else "normal"),
        fg=COLOR_TEXT_MUTED if muted else COLOR_TEXT,
        bg=bg,
        justify="left",
    )


def make_card(parent, padx: int = 20, pady: int = 16) -> tk.Frame:
    """White card with 1px border. Returns the frame directly — caller places it."""
    return tk.Frame(parent, bg=COLOR_SURFACE, padx=padx, pady=pady,
                    highlightthickness=1, highlightbackground=COLOR_BORDER,
                    relief="flat")

# ─── Permission dialog ────────────────────────────────────────────────────────

class PermissionDialog:
    def __init__(self, parent, title: str, description: str, needs_password: bool = False):
        self.allowed  = False
        self.password = ""

        dialog = tk.Toplevel(parent)
        dialog.title(title)
        dialog.configure(bg=COLOR_BG)
        dialog.resizable(False, False)
        dialog.grab_set()

        dw = 520
        dh = 310 if needs_password else 230
        px = parent.winfo_rootx() + (parent.winfo_width()  - dw) // 2
        py = parent.winfo_rooty() + (parent.winfo_height() - dh) // 2
        dialog.geometry(f"{dw}x{dh}+{px}+{py}")

        top = tk.Frame(dialog, bg=COLOR_SIDEBAR, pady=18)
        top.pack(fill="x")
        tk.Label(top, text=f"  \U0001f512  {title}",
                 font=(FONT, 13, "bold"), fg="#ffffff", bg=COLOR_SIDEBAR,
                 ).pack(anchor="w", padx=20)

        body = tk.Frame(dialog, bg=COLOR_BG, padx=28, pady=16)
        body.pack(fill="both", expand=True)
        make_label(body, description, size=10).pack(anchor="w", pady=(0, 12))

        password_var = tk.StringVar()
        if needs_password:
            make_label(body, "Пароль sudo:", size=9, muted=True).pack(anchor="w")
            pw = make_entry(body, password_var, show="\u2022", width=38)
            pw.pack(anchor="w", pady=(4, 0))
            pw.focus_set()

        btn_row = tk.Frame(dialog, bg=COLOR_BG, padx=28, pady=(0, 18))
        btn_row.pack(fill="x")

        def on_allow():
            self.allowed  = True
            self.password = password_var.get()
            dialog.destroy()

        def on_cancel():
            dialog.destroy()

        RoundedButton(btn_row, "Разрешить", on_allow).pack(side="right", padx=(8, 0))
        RoundedButton(btn_row, "Отмена",    on_cancel, secondary=True).pack(side="right")

        dialog.bind("<Return>", lambda _: on_allow())
        dialog.bind("<Escape>", lambda _: on_cancel())
        dialog.wait_window()

# ─── Sudo runner ──────────────────────────────────────────────────────────────

class SudoRunner:
    def __init__(self):
        self.cached_password = ""

    def run(self, command: list, parent_window, description: str, log_callback=None) -> int:
        # Re-use cached password (skip dialog on second call)
        if self.cached_password:
            code = self._run_with_password(command, self.cached_password, log_callback)
            if code != 1:
                return code

        password = self._ask_system_password(description)
        if password is None:
            # No system dialog available — fall back to tkinter modal
            dialog = PermissionDialog(
                parent_window,
                title="Требуются права администратора",
                description=description,
                needs_password=True,
            )
            if not dialog.allowed:
                raise RuntimeError("Пользователь отменил операцию с правами администратора.")
            password = dialog.password

        self.cached_password = password
        return self._run_with_password(command, self.cached_password, log_callback)

    # ── System password dialogs ───────────────────────────────────────────────

    def _ask_system_password(self, description: str) -> str | None:
        """
        Show a native OS password dialog.
        Tries zenity (GNOME/GTK) → kdialog (KDE) → None (caller falls back to tkinter).
        """
        title = "Pulse — требуются права администратора"

        # zenity — available on GNOME, Xfce, most GTK desktops
        if is_command_available("zenity"):
            try:
                result = subprocess.run(
                    ["zenity", "--password", f"--title={title}"],
                    capture_output=True, text=True, timeout=120,
                )
                if result.returncode == 0:
                    return result.stdout.strip()
                return None  # user pressed Cancel
            except (subprocess.TimeoutExpired, OSError):
                pass

        # kdialog — KDE / Qt desktops
        if is_command_available("kdialog"):
            try:
                result = subprocess.run(
                    ["kdialog", "--password",
                     f"Введите пароль sudo для выполнения:\n{description}",
                     "--title", title],
                    capture_output=True, text=True, timeout=120,
                )
                if result.returncode == 0:
                    return result.stdout.strip()
                return None
            except (subprocess.TimeoutExpired, OSError):
                pass

        return None  # no system dialog found

    def _run_with_password(self, command: list, password: str, log_callback=None) -> int:
        process = subprocess.Popen(
            ["sudo", "-S"] + command,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        stdout, _ = process.communicate(input=password + "\n")
        if log_callback:
            for line in stdout.splitlines():
                if line.strip():
                    log_callback(f"   {line}")
        return process.returncode

# ─── Installer config (model) ─────────────────────────────────────────────────

class InstallerConfig:
    def __init__(self):
        self.vcpkg_path = tk.StringVar(value=DEFAULT_VCPKG_PATH)

        self.db_user     = tk.StringVar(value=DEFAULT_DB_USER)
        self.db_password = tk.StringVar()
        self.db_name     = tk.StringVar(value=DEFAULT_DB_NAME)
        self.db_port     = tk.StringVar(value=DEFAULT_DB_PORT)

        self.employee_full_name = tk.StringVar()
        self.employee_email     = tk.StringVar()
        self.employee_password  = tk.StringVar()
        self.employee_position  = tk.StringVar(value=DEFAULT_EMPLOYEE_POSITION)

        self.storage_path           = tk.StringVar(value="storage")
        self.http_port              = tk.StringVar(value=DEFAULT_HTTP_PORT)
        self.should_create_shortcut = tk.BooleanVar(value=True)

# ─── Installer (steps logic) ──────────────────────────────────────────────────

class Installer:
    def __init__(self, config: InstallerConfig, sudo_runner: SudoRunner,
                 parent_window, log_callback, progress_callback):
        self.config        = config
        self.sudo_runner   = sudo_runner
        self.parent_window = parent_window
        self.log           = log_callback
        self.set_progress  = progress_callback

    def run(self):
        project_root  = get_project_root()
        build_bin_dir = get_build_bin_directory()

        self._build_server(project_root)
        self._generate_config_files(build_bin_dir)
        self._write_docker_compose(project_root)
        self._start_postgres_container(project_root)
        self._generate_and_apply_schema(build_bin_dir)
        self._create_startup_scripts(project_root, build_bin_dir)
        self._create_desktop_shortcut()

    # ── Steps ─────────────────────────────────────────────────────────────────

    def _build_server(self, project_root: Path):
        self.log(f"[1/{TOTAL_INSTALL_STEPS}] Сборка сервера Pulse...")
        self.set_progress(2, "Установка зависимостей сборки...")

        self._install_build_dependencies()
        self.set_progress(8)

        self._ensure_vcpkg()
        self.set_progress(12)

        self._cmake_configure(project_root)
        self.set_progress(16, "Компиляция сервера...")

        self._cmake_build(project_root)

        if not get_server_binary_path().exists():
            raise RuntimeError(f"Бинарник не найден после сборки: {get_server_binary_path()}")

        self.log(f"   \u2713 Сервер собран: {get_server_binary_path()}")
        self.set_progress(40)

    def _install_build_dependencies(self):
        if get_current_platform() != "linux":
            return
        packages = [
            "build-essential", "cmake", "g++-14", "ninja-build",
            "git", "curl", "zip", "unzip", "tar", "libssl-dev", "pkg-config",
        ]
        self.log("   Установка системных пакетов сборки...")
        self.sudo_runner.run(
            ["apt-get", "install", "-y"] + packages,
            parent_window=self.parent_window,
            description=(
                "Установщику необходимо установить пакеты для сборки C++ сервера:\n\n"
                "  cmake, g++-14, ninja-build, git, curl, libssl-dev, pkg-config"
            ),
            log_callback=self.log,
        )

    def _ensure_vcpkg(self):
        vcpkg_dir = Path(self.config.vcpkg_path.get())
        if (vcpkg_dir / "vcpkg").exists():
            self.log(f"   vcpkg найден: {vcpkg_dir}")
            return
        self.log(f"   Установка vcpkg в {vcpkg_dir}...")
        subprocess.run(
            ["git", "clone", "https://github.com/microsoft/vcpkg.git", str(vcpkg_dir)],
            capture_output=True,
        )
        result = subprocess.run(
            ["bash", str(vcpkg_dir / "bootstrap-vcpkg.sh")],
            capture_output=True, text=True,
        )
        if result.returncode != 0:
            raise RuntimeError(f"Не удалось собрать vcpkg: {result.stderr[:300]}")
        self.log("   \u2713 vcpkg установлен")

    def _cmake_configure(self, project_root: Path):
        vcpkg_toolchain = (
            Path(self.config.vcpkg_path.get()) / "scripts" / "buildsystems" / "vcpkg.cmake"
        )
        self.log("   cmake: настройка проекта...")
        result = subprocess.run(
            [
                "cmake", "-B", "build",
                "-DCMAKE_BUILD_TYPE=Release",
                f"-DCMAKE_TOOLCHAIN_FILE={vcpkg_toolchain}",
                "-G", "Ninja",
            ],
            cwd=str(project_root),
            capture_output=True, text=True,
        )
        if result.returncode != 0:
            self.log(f"   [ОШИБКА]\n{result.stderr[-600:]}")
            raise RuntimeError("cmake configure завершился с ошибкой")
        self.log("   \u2713 cmake configure выполнен")

    def _cmake_build(self, project_root: Path):
        cpu_count = get_cpu_count()
        self.log(f"   cmake: сборка ({cpu_count} потоков)...")
        process = subprocess.Popen(
            ["cmake", "--build", "build", f"-j{cpu_count}"],
            cwd=str(project_root),
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
        )
        for line in process.stdout:
            if line.strip():
                self.log(f"   {line.rstrip()}")
        process.wait()
        if process.returncode != 0:
            raise RuntimeError("cmake build завершился с ошибкой")
        self.log("   \u2713 Сборка завершена")

    def _generate_config_files(self, build_bin_dir: Path):
        self.log(f"[2/{TOTAL_INSTALL_STEPS}] Создание конфигурационных файлов...")
        self.set_progress(42, "Создание конфигурационных файлов...")
        build_bin_dir.mkdir(parents=True, exist_ok=True)

        self._write_json(build_bin_dir / "db_config.json", {
            "host":     "localhost",
            "port":     int(self.config.db_port.get()),
            "dbname":   self.config.db_name.get(),
            "user":     self.config.db_user.get(),
            "password": self.config.db_password.get(),
        })
        self._write_json(build_bin_dir / "web_config.json", {
            "port":         int(self.config.http_port.get()),
            "storage_root": self.config.storage_path.get(),
        })
        self._write_json(build_bin_dir / "grpc_config.json", {
            "messenger_grpc_address":    GRPC_MESSENGER_ADDRESS,
            "mail_grpc_address":         GRPC_MAIL_ADDRESS,
            "file_manager_grpc_address": GRPC_FILE_MANAGER_ADDRESS,
            "board_grpc_address":        GRPC_BOARD_ADDRESS,
            "calendar_grpc_address":     GRPC_CALENDAR_ADDRESS,
        })
        self._write_json(build_bin_dir / "install_config.json", {
            "employees": [{
                "fullName":          self.config.employee_full_name.get(),
                "email":             self.config.employee_email.get(),
                "position":          self.config.employee_position.get(),
                "password_hash":     self.config.employee_password.get(),
                "status":            "работает",
                "accessibleFolders": [],
            }],
            "departments": [{
                "name":        DEFAULT_DEPARTMENT_NAME,
                "description": DEFAULT_DEPARTMENT_DESCRIPTION,
                "head":        self.config.employee_full_name.get(),
            }],
            "chats": [],
        })

        storage = Path(self.config.storage_path.get())
        if not storage.is_absolute():
            storage = build_bin_dir / storage
        storage.mkdir(parents=True, exist_ok=True)
        self.log("   \u2713 Конфигурационные файлы созданы")
        self.set_progress(48)

    def _write_docker_compose(self, project_root: Path):
        self.log(f"[3/{TOTAL_INSTALL_STEPS}] Подготовка docker-compose.yml...")
        self.set_progress(50, "Подготовка Docker Compose...")

        db_user     = self.config.db_user.get()
        db_password = self.config.db_password.get()
        db_name     = self.config.db_name.get()
        db_port     = self.config.db_port.get()

        content = (
            "version: '3.8'\nservices:\n"
            "  postgres:\n    image: postgres:15-alpine\n"
            f"    container_name: {POSTGRES_CONTAINER_NAME}\n"
            "    environment:\n"
            f"      POSTGRES_PASSWORD: {db_password}\n"
            f"      POSTGRES_USER: {db_user}\n"
            f"      POSTGRES_DB: {db_name}\n"
            f"    ports:\n      - \"{db_port}:5432\"\n"
            "    volumes:\n      - pgdata:/var/lib/postgresql/data\n"
            "    restart: unless-stopped\n    healthcheck:\n"
            f"      test: [\"CMD-SHELL\", \"pg_isready -U {db_user}\"]\n"
            "      interval: 5s\n      timeout: 5s\n      retries: 10\n"
            "volumes:\n  pgdata:\n"
        )
        (project_root / "docker-compose.yml").write_text(content, encoding="utf-8")
        self.log("   \u2713 docker-compose.yml записан")
        self.set_progress(53)

    def _start_postgres_container(self, project_root: Path):
        self.log(f"[4/{TOTAL_INSTALL_STEPS}] Запуск PostgreSQL в Docker...")
        self.set_progress(55, "Запуск PostgreSQL...")
        code = run_docker_compose(["up", "-d", "postgres"], project_root, self.log)
        if code != 0:
            raise RuntimeError("Не удалось запустить PostgreSQL контейнер")
        self.log(f"   Ожидание готовности ({POSTGRES_STARTUP_WAIT_SECONDS} сек.)...")
        time.sleep(POSTGRES_STARTUP_WAIT_SECONDS)
        self.log("   \u2713 PostgreSQL запущен")
        self.set_progress(65)

    def _generate_and_apply_schema(self, build_bin_dir: Path):
        self.log(f"[5/{TOTAL_INSTALL_STEPS}] Генерация и применение схемы БД...")
        self.set_progress(67, "Генерация схемы базы данных...")

        schema_path   = build_bin_dir / "schema.sql"
        config_path   = build_bin_dir / "install_config.json"
        server_binary = get_server_binary_path()

        result = subprocess.run(
            [str(server_binary)],
            input=f"1\n{config_path}\n{schema_path}\n4\n",
            capture_output=True, text=True, cwd=str(build_bin_dir),
        )
        if not schema_path.exists():
            self.log(f"   [ОШИБКА] {result.stdout[:300]}")
            raise RuntimeError("Не удалось сгенерировать схему базы данных")

        self.log(f"   \u2713 schema.sql создан ({schema_path.stat().st_size} байт)")
        self.set_progress(74)

        db_user = self.config.db_user.get()
        db_pass = self.config.db_password.get()
        db_name = self.config.db_name.get()

        setup_sql = (
            f"DO $$ BEGIN IF NOT EXISTS (SELECT FROM pg_roles WHERE rolname='{db_user}') "
            f"THEN CREATE USER {db_user} WITH PASSWORD '{db_pass}'; END IF; END $$; "
            f"SELECT 'CREATE DATABASE {db_name}' WHERE NOT EXISTS "
            f"(SELECT FROM pg_database WHERE datname='{db_name}')\\gexec "
            f"GRANT ALL PRIVILEGES ON DATABASE {db_name} TO {db_user};"
        )
        subprocess.run(
            ["docker", "exec", POSTGRES_CONTAINER_NAME,
             "psql", "-U", "postgres", "-c", setup_sql],
            capture_output=True,
        )
        subprocess.run(
            ["docker", "cp", str(schema_path), f"{POSTGRES_CONTAINER_NAME}:/tmp/schema.sql"],
            capture_output=True,
        )
        result = subprocess.run(
            ["docker", "exec", POSTGRES_CONTAINER_NAME,
             "psql", "-U", db_user, "-d", db_name, "-f", "/tmp/schema.sql"],
            capture_output=True, text=True,
        )
        if result.returncode != 0:
            self.log(f"   [ПРЕДУПРЕЖДЕНИЕ] {result.stderr[:200]}")
        else:
            self.log("   \u2713 Схема применена")
        self.set_progress(82)

    def _create_startup_scripts(self, project_root: Path, build_bin_dir: Path):
        self.log(f"[6/{TOTAL_INSTALL_STEPS}] Создание скриптов запуска...")
        self.set_progress(85, "Создание скриптов запуска...")

        rel_bin       = build_bin_dir.relative_to(project_root)
        rel_bin_posix = rel_bin.as_posix()
        rel_bin_win   = str(rel_bin).replace("/", "\\")

        sh = (
            "#!/bin/bash\n"
            "cd \"$(dirname \"${BASH_SOURCE[0]}\")\"\n"
            "echo '[Pulse] Запуск PostgreSQL...'\n"
            "docker compose up -d postgres\n"
            "sleep 3\n"
            f"printf '2\\n' | ./{rel_bin_posix}/server\n"
        )
        stop = (
            "#!/bin/bash\n"
            "cd \"$(dirname \"${BASH_SOURCE[0]}\")\"\n"
            f"pkill -f '{rel_bin_posix}/server' 2>/dev/null\n"
            "docker compose down\n"
            "echo '[Pulse] Остановлен.'\n"
        )
        bat = (
            "@echo off\ncd /d \"%~dp0\"\n"
            "echo [Pulse] Запуск PostgreSQL...\n"
            "docker compose up -d postgres\n"
            "timeout /t 5 /nobreak > nul\n"
            f"echo 2 | .\\{rel_bin_win}\\server.exe\n"
        )

        for name, content, mode in [
            ("start.sh",  sh,   0o755),
            ("stop.sh",   stop, 0o755),
            ("start.bat", bat,  None),
        ]:
            p = project_root / name
            p.write_text(content, encoding="utf-8")
            if mode:
                p.chmod(mode)

        self.log("   \u2713 start.sh / stop.sh / start.bat созданы")
        self.set_progress(91)

    def _create_desktop_shortcut(self):
        self.log(f"[7/{TOTAL_INSTALL_STEPS}] Создание ярлыка на рабочем столе...")
        self.set_progress(94, "Создание ярлыка...")

        if not self.config.should_create_shortcut.get():
            self.log("   — Пропущено")
            return

        ok = (create_linux_desktop_shortcut if get_current_platform() == "linux"
              else create_windows_desktop_shortcut)(ADMIN_PANEL_URL, SHORTCUT_NAME)
        self.log("   \u2713 Ярлык создан" if ok else "   [ПРЕДУПРЕЖДЕНИЕ] Рабочий стол не найден")

    @staticmethod
    def _write_json(path: Path, data: dict):
        path.write_text(json.dumps(data, indent=4, ensure_ascii=False), encoding="utf-8")

# ─── Wizard UI ────────────────────────────────────────────────────────────────

STEP_LABELS = [
    "Старт", "Требования", "Сборка",
    "База данных", "Аккаунт", "Параметры", "Установка",
]


class WizardApp:
    """
    Main wizard (MVC).  Controller + View = WizardApp.  Model = InstallerConfig.
    Layout rows:  0=header  1=step-bar  2=content  3=log-strip  4=nav-bar
    """

    def __init__(self):
        self.root = tk.Tk()
        self.root.title(f"{APP_NAME} — Мастер установки")
        self.root.geometry(f"{WINDOW_WIDTH}x{WINDOW_HEIGHT}")
        self.root.minsize(WINDOW_MIN_WIDTH, WINDOW_MIN_HEIGHT)
        self.root.configure(bg=COLOR_BG)
        self._center_window()

        self.installer_config = InstallerConfig()
        self.sudo_runner      = SudoRunner()
        self.current_page     = 0

        # Shared log widgets (created in _build_log_strip / _page_install)
        self._log_strip_text:   tk.Text | None = None
        self.install_log_text:  tk.Text | None = None
        self.install_progress_var: tk.DoubleVar | None = None
        self.install_status_label: tk.Label     | None = None
        self._progress_fill:    tk.Frame        | None = None

        # Pulse animation state
        self._pulse_phase = 0.0
        self._logo_box: tk.Frame | None = None

        self.pages = [
            self._page_welcome,
            self._page_prerequisites,
            self._page_build_config,
            self._page_database,
            self._page_admin_account,
            self._page_options,
            self._page_install,
            self._page_done,
        ]

        self._build_root_layout()
        self._show_page(0)
        self._animate_pulse()

    def run(self):
        self.root.mainloop()

    # ── Root layout ───────────────────────────────────────────────────────────

    def _build_root_layout(self):
        self.root.rowconfigure(0, weight=0)   # header
        self.root.rowconfigure(1, weight=0)   # step indicator
        self.root.rowconfigure(2, weight=1)   # content
        self.root.rowconfigure(3, weight=0)   # log strip
        self.root.rowconfigure(4, weight=0)   # nav bar
        self.root.columnconfigure(0, weight=1)

        self._build_header()
        self._build_step_indicator()
        self._build_content_area()
        self._build_log_strip()
        self._build_nav_bar()

    # ── Header ────────────────────────────────────────────────────────────────

    def _build_header(self):
        header = tk.Frame(self.root, bg=COLOR_SIDEBAR, height=72)
        header.grid(row=0, column=0, sticky="ew")
        header.grid_propagate(False)
        header.columnconfigure(1, weight=1)

        self._logo_box = tk.Frame(header, bg=COLOR_ACCENT, width=46, height=46)
        self._logo_box.grid(row=0, column=0, padx=22, pady=13)
        self._logo_box.grid_propagate(False)
        tk.Label(
            self._logo_box, text="P",
            font=(FONT, 22, "bold"), fg="#ffffff", bg=COLOR_ACCENT,
        ).place(relx=0.5, rely=0.5, anchor="center")

        title_frame = tk.Frame(header, bg=COLOR_SIDEBAR)
        title_frame.grid(row=0, column=1, sticky="w")
        tk.Label(title_frame, text=APP_NAME,
                 font=(FONT, 17, "bold"), fg="#ffffff", bg=COLOR_SIDEBAR).pack(side="left")
        tk.Label(title_frame, text="  Мастер установки",
                 font=(FONT, 11), fg="#94a3b8", bg=COLOR_SIDEBAR).pack(side="left", pady=2)

        ver = f"{platform.system()} {platform.release()}"
        tk.Label(header, text=ver, font=(FONT, 8), fg="#475569",
                 bg=COLOR_SIDEBAR).grid(row=0, column=2, padx=20)

    # ── Step indicator ────────────────────────────────────────────────────────

    def _build_step_indicator(self):
        bar = tk.Frame(self.root, bg=COLOR_SIDEBAR, height=44)
        bar.grid(row=1, column=0, sticky="ew")
        bar.grid_propagate(False)

        self.step_dot_labels = []
        center = tk.Frame(bar, bg=COLOR_SIDEBAR)
        center.place(relx=0.5, rely=0.5, anchor="center")

        for i, label in enumerate(STEP_LABELS):
            col = tk.Frame(center, bg=COLOR_SIDEBAR)
            col.pack(side="left", padx=5)

            dot = tk.Label(col, text="\u25cf", font=(FONT, 11),
                           fg="#334155", bg=COLOR_SIDEBAR)
            dot.pack()
            tk.Label(col, text=label, font=(FONT, 7),
                     fg="#475569", bg=COLOR_SIDEBAR).pack()
            self.step_dot_labels.append(dot)

            if i < len(STEP_LABELS) - 1:
                tk.Label(center, text="\u2500\u2500", fg="#334155",
                         bg=COLOR_SIDEBAR, font=(FONT, 9)).pack(side="left", padx=2)

    # ── Content area ──────────────────────────────────────────────────────────

    def _build_content_area(self):
        self.content_frame = tk.Frame(self.root, bg=COLOR_BG)
        self.content_frame.grid(row=2, column=0, sticky="nsew", padx=32, pady=(14, 0))
        self.content_frame.columnconfigure(0, weight=1)
        self.content_frame.rowconfigure(0, weight=1)

    # ── Persistent log strip ──────────────────────────────────────────────────

    def _build_log_strip(self):
        """Dark terminal log strip always visible between content and nav bar."""
        outer = tk.Frame(self.root, bg=COLOR_LOG_BG, height=LOG_STRIP_HEIGHT)
        outer.grid(row=3, column=0, sticky="ew", padx=0, pady=(10, 0))
        outer.grid_propagate(False)
        outer.columnconfigure(0, weight=1)
        outer.rowconfigure(1, weight=1)

        # Title bar
        title_bar = tk.Frame(outer, bg="#1e293b", height=22)
        title_bar.grid(row=0, column=0, sticky="ew")
        title_bar.grid_propagate(False)
        tk.Label(title_bar, text="  Журнал операций",
                 font=(FONT, 8), fg="#64748b", bg="#1e293b",
                 anchor="w").pack(side="left", fill="y")

        # Log text
        log_frame = tk.Frame(outer, bg=COLOR_LOG_BG)
        log_frame.grid(row=1, column=0, sticky="nsew")
        log_frame.columnconfigure(0, weight=1)
        log_frame.rowconfigure(0, weight=1)

        self._log_strip_text = tk.Text(
            log_frame,
            bg=COLOR_LOG_BG, fg=COLOR_LOG_TEXT,
            font=(MONO, 8),
            relief="flat", state="disabled", wrap="word",
            selectbackground=COLOR_ACCENT,
            pady=4,
        )
        sb = tk.Scrollbar(log_frame, command=self._log_strip_text.yview,
                          bg=COLOR_LOG_BG, troughcolor="#1e293b",
                          relief="flat", bd=0, width=8)
        self._log_strip_text.configure(yscrollcommand=sb.set)
        sb.grid(row=0, column=1, sticky="ns")
        self._log_strip_text.grid(row=0, column=0, sticky="nsew", padx=(10, 0))

    # ── Nav bar ───────────────────────────────────────────────────────────────

    def _build_nav_bar(self):
        bar = tk.Frame(self.root, bg=COLOR_SURFACE, height=68, bd=0)
        bar.grid(row=4, column=0, sticky="ew")
        bar.grid_propagate(False)

        tk.Frame(bar, bg=COLOR_BORDER, height=1).pack(fill="x")

        inner = tk.Frame(bar, bg=COLOR_SURFACE)
        inner.pack(fill="both", expand=True, padx=28)

        self.back_btn = RoundedButton(inner, "\u2190  Назад", self._go_back,
                                      secondary=True, padx=24, pady=12)
        self.back_btn.pack(side="left", pady=14)

        self.next_btn = RoundedButton(inner, "Далее  \u2192", self._go_next,
                                      padx=32, pady=12)
        self.next_btn.pack(side="right", pady=14)

    # ── Navigation ────────────────────────────────────────────────────────────

    def _show_page(self, index: int):
        for w in self.content_frame.winfo_children():
            w.destroy()

        self.current_page = index
        is_first   = index == 0
        is_install = index == len(self.pages) - 2
        is_done    = index == len(self.pages) - 1

        self.back_btn.config(
            state="disabled" if is_first or is_install or is_done else "normal"
        )
        if is_done:
            self.next_btn.config(text="Закрыть  \u2715", state="normal",
                                 command=self.root.quit)
        elif is_install:
            self.next_btn.config(text="Установить  \u25b6", state="normal",
                                 command=self._start_installation)
        else:
            self.next_btn.config(text="Далее  \u2192", state="normal",
                                 command=self._go_next)

        dot_index = min(index, len(STEP_LABELS) - 1)
        for i, dot in enumerate(self.step_dot_labels):
            if i < dot_index:
                dot.config(fg=COLOR_ACCENT)
            elif i == dot_index:
                dot.config(fg="#ffffff")
            else:
                dot.config(fg="#334155")

        self.pages[index]()

    def _go_next(self):
        if not self._validate():
            return
        if self.current_page < len(self.pages) - 1:
            self._show_page(self.current_page + 1)

    def _go_back(self):
        if self.current_page > 0:
            self._show_page(self.current_page - 1)

    def _validate(self) -> bool:
        p = self.current_page
        if p == 3:
            if not self.installer_config.db_password.get().strip():
                messagebox.showwarning("Ошибка", "Введите пароль базы данных.", parent=self.root)
                return False
        if p == 4:
            if not self.installer_config.employee_full_name.get().strip():
                messagebox.showwarning("Ошибка", "Введите полное имя.", parent=self.root)
                return False
            if "@" not in self.installer_config.employee_email.get():
                messagebox.showwarning("Ошибка", "Введите корректный email.", parent=self.root)
                return False
            if len(self.installer_config.employee_password.get()) < 4:
                messagebox.showwarning("Ошибка", "Пароль должен быть не менее 4 символов.", parent=self.root)
                return False
        return True

    # ── Pages ─────────────────────────────────────────────────────────────────

    def _page_welcome(self):
        frame = self._make_page_frame()

        hero = make_card(frame, padx=48, pady=40)
        hero.pack(fill="both", expand=True)

        tk.Label(hero, text=APP_NAME,
                 font=(FONT, 40, "bold"), fg=COLOR_ACCENT, bg=COLOR_SURFACE).pack(pady=(0, 4))
        tk.Label(hero, text="Корпоративная система",
                 font=(FONT, 13), fg=COLOR_TEXT_MUTED, bg=COLOR_SURFACE).pack()

        tk.Frame(hero, bg=COLOR_BORDER, height=1).pack(fill="x", pady=28)

        info = tk.Frame(hero, bg=COLOR_SURFACE)
        info.pack(fill="x")

        # Left: steps
        left = tk.Frame(info, bg=COLOR_SURFACE)
        left.pack(side="left", fill="both", expand=True)

        steps = [
            ("\u2460", "Проверка зависимостей",   "Docker, cmake, git"),
            ("\u2461", "Сборка C++ сервера",       "cmake + vcpkg + Ninja"),
            ("\u2462", "Запуск PostgreSQL",        "Docker-контейнер"),
            ("\u2463", "Схема базы данных",        "Генерация и применение"),
            ("\u2464", "Скрипты и ярлык",          "start.sh, ярлык на рабочем столе"),
        ]
        for num, title, detail in steps:
            row = tk.Frame(left, bg=COLOR_SURFACE)
            row.pack(fill="x", pady=5)
            tk.Label(row, text=num, font=(FONT, 12, "bold"),
                     fg=COLOR_ACCENT, bg=COLOR_SURFACE, width=3).pack(side="left")
            tk.Label(row, text=title, font=(FONT, 10, "bold"),
                     fg=COLOR_TEXT, bg=COLOR_SURFACE).pack(side="left")
            tk.Label(row, text=f"  —  {detail}", font=(FONT, 9),
                     fg=COLOR_TEXT_MUTED, bg=COLOR_SURFACE).pack(side="left")

        # Right: system info
        right = tk.Frame(info, bg=COLOR_SURFACE_ALT, padx=16, pady=16)
        right.pack(side="right", fill="y", padx=(20, 0))

        sys_items = [
            ("ОС",       f"{platform.system()} {platform.release()}"),
            ("Python",   sys.version.split()[0]),
            ("CPU",      f"{get_cpu_count()} ядер"),
            ("Корень",   str(get_project_root())),
        ]
        for k, v in sys_items:
            r = tk.Frame(right, bg=COLOR_SURFACE_ALT)
            r.pack(fill="x", pady=3)
            tk.Label(r, text=f"{k}:", font=(FONT, 8), fg=COLOR_TEXT_MUTED,
                     bg=COLOR_SURFACE_ALT, width=7, anchor="w").pack(side="left")
            tk.Label(r, text=v, font=(MONO, 8), fg=COLOR_TEXT,
                     bg=COLOR_SURFACE_ALT, anchor="w").pack(side="left")

        self._strip_log("Добро пожаловать в установщик Pulse. Нажмите «Далее» для начала.")

    def _page_prerequisites(self):
        frame = self._make_page_frame()
        self._page_title(frame, "Проверка системных требований")

        card = make_card(frame)
        card.pack(fill="both", expand=True)

        self._strip_log("Проверка системных требований...")

        # ── Define checks ────────────────────────────────────────────────────
        # (label, check_fn, required, apt_package_or_None)
        CHECKS = [
            ("Docker Engine",  is_docker_installed,              True,  None),
            ("Docker Compose", is_docker_compose_available,      True,  None),
            ("cmake",          lambda: is_command_available("cmake"),  False, "cmake"),
            ("git",            lambda: is_command_available("git"),    False, "git"),
            ("ninja-build",    lambda: is_command_available("ninja"),  False, "ninja-build"),
        ]

        results = []
        docker_ok = compose_ok = False
        for label, check_fn, required, pkg in CHECKS:
            self._strip_log(f"  Проверка: {label}...")
            self.root.update_idletasks()
            ok = check_fn()
            results.append((label, ok, required, pkg))
            if label == "Docker Engine":  docker_ok  = ok
            if label == "Docker Compose": compose_ok = ok
            self._strip_log(f"  {'✓' if ok else '✗'} {label}")

        # ── Rows with per-tool install buttons ───────────────────────────────
        for label, ok, required, pkg in results:
            row = tk.Frame(card, bg=COLOR_SURFACE)
            row.pack(fill="x", pady=4)

            color = COLOR_SUCCESS if ok else (COLOR_DANGER if required else COLOR_TEXT_MUTED)
            tk.Label(row, text="\u25cf", font=(FONT, 13), fg=color,
                     bg=COLOR_SURFACE, width=3).pack(side="left")
            tk.Label(row, text=label,
                     font=(FONT, 10, "bold" if required else "normal"),
                     fg=COLOR_TEXT, bg=COLOR_SURFACE).pack(side="left")

            if ok:
                tk.Label(row, text="Установлен", font=(FONT, 9),
                         fg=COLOR_SUCCESS, bg=COLOR_SURFACE).pack(side="right", padx=4)
            elif pkg is None:
                # Docker — global button below
                tk.Label(row, text="Не найден — установите ниже", font=(FONT, 9),
                         fg=COLOR_DANGER, bg=COLOR_SURFACE).pack(side="right", padx=4)
            else:
                # Optional tool — show install button inline
                def _make_install(p=pkg):
                    def _fn():
                        self.next_btn.config(state="disabled")
                        self.back_btn.config(state="disabled")
                        threading.Thread(
                            target=lambda: self._install_package_and_recheck(p),
                            daemon=True,
                        ).start()
                    return _fn
                RoundedButton(row, f"Установить {pkg}", _make_install(),
                              padx=14, pady=5, font_size=9).pack(side="right", padx=4)
                tk.Label(row, text="Не установлен", font=(FONT, 9),
                         fg=COLOR_WARNING_TEXT, bg=COLOR_SURFACE).pack(side="right", padx=(0, 8))

        tk.Frame(card, bg=COLOR_BORDER, height=1).pack(fill="x", pady=10)

        critical_missing = not docker_ok or not compose_ok

        if critical_missing:
            warn = tk.Frame(card, bg=COLOR_WARNING_BG, padx=16, pady=14)
            warn.pack(fill="x")

            make_label(warn, "\u26a0  Docker не найден — он необходим для работы Pulse.",
                       size=10, bold=True, bg=COLOR_WARNING_BG).pack(anchor="w")
            make_label(warn,
                       "Нажмите «Установить Docker автоматически» — установщик запустит\n"
                       "официальный скрипт установки и перепроверит требования.",
                       size=9, bg=COLOR_WARNING_BG).pack(anchor="w", pady=(4, 8))

            install_cmd = "curl -fsSL https://get.docker.com | sh"
            cmd_box = tk.Frame(warn, bg=COLOR_LOG_BG, padx=12, pady=7)
            cmd_box.pack(fill="x")
            tk.Label(cmd_box, text=install_cmd, font=(MONO, 9),
                     fg=COLOR_LOG_TEXT, bg=COLOR_LOG_BG, anchor="w").pack(fill="x")

            btn_row = tk.Frame(warn, bg=COLOR_WARNING_BG)
            btn_row.pack(fill="x", pady=(10, 0))

            def install_docker():
                self.next_btn.config(state="disabled")
                self.back_btn.config(state="disabled")
                threading.Thread(target=self._install_docker_and_recheck, daemon=True).start()

            def copy_cmd():
                self.root.clipboard_clear()
                self.root.clipboard_append(install_cmd)

            RoundedButton(btn_row, "  Установить Docker автоматически  ",
                          install_docker, padx=20, pady=10).pack(side="left", padx=(0, 8))
            RoundedButton(btn_row, "\u21bb  Повторить проверку",
                          lambda: self._show_page(self.current_page),
                          secondary=True, pady=10).pack(side="left", padx=(0, 8))
            RoundedButton(btn_row, "Скопировать команду",
                          copy_cmd, secondary=True, pady=10).pack(side="left")

            self.next_btn.config(state="disabled")
            self._strip_log("Docker не установлен. Нажмите «Установить Docker автоматически».")
        else:
            ok_box = tk.Frame(card, bg="#f0fdf4", padx=16, pady=12)
            ok_box.pack(fill="x")
            make_label(ok_box, "\u2713  Все обязательные компоненты найдены.",
                       size=10, bold=True, bg="#f0fdf4").pack(anchor="w")
            if not all(ok for _, ok, _, _ in results):
                make_label(ok_box,
                           "Отсутствующие инструменты (cmake/git/ninja) будут установлены\n"
                           "автоматически на шаге сборки — или установите их выше.",
                           size=9, bg="#f0fdf4").pack(anchor="w", pady=(4, 0))
            self._strip_log("\u2713 Проверка завершена. Все обязательные компоненты доступны.")

    def _install_package_and_recheck(self, package: str):
        """Install a single apt package then refresh the prerequisites page."""
        self._strip_log(f"Установка {package}...")
        if get_current_platform() != "linux":
            self._strip_log("[ОШИБКА] Автоустановка поддерживается только на Linux.")
            self.root.after(0, lambda: self.back_btn.config(state="normal"))
            self.root.after(0, lambda: self.next_btn.config(state="normal"))
            return

        password = self._get_sudo_password_from_thread(
            f"Установить пакет {package} для сборки C++ сервера Pulse."
        )
        if not password:
            self._strip_log(f"[ОТМЕНА] Установка {package} отменена.")
            self.root.after(0, lambda: self.back_btn.config(state="normal"))
            self.root.after(0, lambda: self.next_btn.config(state="disabled"))
            return

        self.sudo_runner.cached_password = password
        code = self.sudo_runner._run_with_password(
            ["apt-get", "install", "-y", package],
            password, self._strip_log,
        )
        if code == 0:
            self._strip_log(f"\u2713 {package} установлен")
        else:
            self._strip_log(f"[ОШИБКА] apt-get завершился с кодом {code}")
        self.root.after(300, lambda: self._show_page(self.current_page))

    def _install_docker_and_recheck(self):
        """Runs in background thread: installs Docker, then refreshes the prerequisites page."""
        self._strip_log("Установка Docker...")

        if get_current_platform() != "linux":
            self._strip_log("[ОШИБКА] Автоустановка поддерживается только на Linux.")
            self.root.after(0, lambda: self.back_btn.config(state="normal"))
            return

        # ── Step 1: obtain sudo password via system dialog ────────────────────
        self._strip_log("  Запрос прав администратора...")
        password = self._get_sudo_password_from_thread(
            "Установка Docker Engine требует прав администратора.\n"
            "Будет выполнен официальный скрипт: https://get.docker.com"
        )
        if not password:
            self._strip_log("[ОТМЕНА] Установка Docker отменена пользователем.")
            self.root.after(0, lambda: self.back_btn.config(state="normal"))
            self.root.after(0, lambda: self.next_btn.config(state="disabled"))
            return
        self.sudo_runner.cached_password = password

        # ── Step 2: download install script (no sudo needed) ─────────────────
        tmp_script = "/tmp/pulse-get-docker.sh"
        self._strip_log("  Загрузка скрипта get.docker.com...")
        dl = subprocess.run(
            ["curl", "-fsSL", "https://get.docker.com", "-o", tmp_script],
            capture_output=True, text=True,
        )
        if dl.returncode != 0:
            self._strip_log(f"[ОШИБКА] Не удалось загрузить скрипт: {dl.stderr[:120]}")
            self.root.after(0, lambda: self.back_btn.config(state="normal"))
            return

        # ── Step 2.5: patch script to tolerate unsigned third-party repos ─────
        # Some systems have repos with missing/expired GPG keys (e.g. AnyDesk).
        # apt-get update exits with code 100 for such repos, killing the Docker
        # install script. --allow-insecure-repositories makes update non-fatal
        # for unsigned repos so Docker installation can proceed.
        try:
            with open(tmp_script) as _f:
                _content = _f.read()
            _content = _content.replace(
                "apt-get -qq update",
                "apt-get -qq update --allow-insecure-repositories",
            )
            with open(tmp_script, "w") as _f:
                _f.write(_content)
        except OSError:
            pass  # proceed with unpatched script

        # ── Step 3: run script as root via sudo -S (password piped, no TTY) ──
        self._strip_log("  Установка Docker (это займёт несколько минут)...")
        process = subprocess.Popen(
            ["sudo", "-S", "-p", "", "bash", tmp_script],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        stdout, _ = process.communicate(input=password + "\n")
        for line in stdout.splitlines()[-30:]:
            if line.strip():
                self._strip_log(f"  {line}")
        if process.returncode != 0:
            if "Could not get lock" in stdout or "Unable to lock" in stdout or "dpkg --configure" in stdout:
                self._strip_log(
                    "[ОШИБКА] Менеджер пакетов занят другим процессом.\n"
                    "  Закройте все открытые менеджеры пакетов (apt, Synaptic, Software Center)\n"
                    "  и нажмите кнопку «Установить Docker» ещё раз."
                )
            elif "is not signed" in stdout or "NO_PUBKEY" in stdout:
                self._strip_log(
                    "[ОШИБКА] В системе есть репозиторий с недействительной подписью GPG.\n"
                    "  Установщик попытался обойти это, но не смог.\n"
                    "  Выполните вручную: sudo apt-get update --allow-insecure-repositories\n"
                    "  затем нажмите «Установить Docker» ещё раз."
                )
            else:
                self._strip_log(f"[ОШИБКА] Установка Docker завершилась с кодом {process.returncode}")
            self.root.after(0, lambda: self.back_btn.config(state="normal"))
            self.root.after(300, lambda: self._show_page(self.current_page))
            return

        # ── Step 4: add current user to docker group ──────────────────────────
        username = os.environ.get("USER") or os.environ.get("LOGNAME", "")
        if username:
            self._strip_log(f"  Добавление '{username}' в группу docker...")
            self.sudo_runner._run_with_password(
                ["usermod", "-aG", "docker", username],
                password, self._strip_log,
            )

        # ── Step 5: start docker service ──────────────────────────────────────
        self._strip_log("  Запуск службы Docker...")
        for svc_cmd in [["systemctl", "start", "docker"], ["service", "docker", "start"]]:
            if self.sudo_runner._run_with_password(svc_cmd, password) == 0:
                break

        self._strip_log("\u2713 Docker установлен. Повторная проверка...")
        self.root.after(500, lambda: self._show_page(self.current_page))

    def _get_sudo_password_from_thread(self, description: str) -> str:
        """
        Safe to call from a background thread.
        Tries system dialog (zenity/kdialog); if unavailable, schedules a tkinter
        dialog on the main thread and waits for the result.
        """
        # System dialogs run in their own process — fully thread-safe
        password = self.sudo_runner._ask_system_password(description)
        if password is not None:
            return password

        # Fallback: must run tkinter dialog on the main thread
        import threading as _threading
        result: list = [None]
        ready = _threading.Event()

        def _show():
            dlg = PermissionDialog(
                self.root,
                title="Требуются права администратора",
                description=description,
                needs_password=True,
            )
            result[0] = dlg.password if dlg.allowed else ""
            ready.set()

        self.root.after(0, _show)
        ready.wait()
        return result[0] or ""

    def _page_build_config(self):
        frame = self._make_page_frame()
        self._page_title(frame, "Настройка сборки")

        card = make_card(frame)
        card.pack(fill="both", expand=True)

        make_label(card,
            "Укажите путь к vcpkg. Если vcpkg не установлен — "
            "установщик загрузит и соберёт его автоматически.",
            size=10, muted=True, bg=COLOR_SURFACE,
        ).pack(anchor="w", pady=(0, 20))

        self._form_field(card, "Путь к vcpkg:", self.installer_config.vcpkg_path, browse_dir=True)

        tk.Frame(card, bg=COLOR_BORDER, height=1).pack(fill="x", pady=20)

        warn = tk.Frame(card, bg=COLOR_WARNING_BG, padx=16, pady=14)
        warn.pack(fill="x")
        make_label(warn,
            "\u23f1  Первая сборка займёт 15–30 минут.\n\n"
            "vcpkg загрузит и скомпилирует gRPC, Protobuf, libpqxx и другие зависимости.\n"
            "Повторные сборки выполняются значительно быстрее (кэш vcpkg).",
            size=9, bg=COLOR_WARNING_BG,
        ).pack(anchor="w")

        vcpkg = self.installer_config.vcpkg_path.get()
        exists = (Path(vcpkg) / "vcpkg").exists()
        self._strip_log(
            f"vcpkg: {'найден' if exists else 'будет загружен автоматически'} ({vcpkg})"
        )

    def _page_database(self):
        frame = self._make_page_frame()
        self._page_title(frame, "Настройка базы данных")

        card = make_card(frame)
        card.pack(fill="both", expand=True)

        make_label(card, "PostgreSQL будет запущен в Docker-контейнере автоматически.",
                   size=9, muted=True, bg=COLOR_SURFACE).pack(anchor="w", pady=(0, 20))

        self._form_field(card, "Пользователь БД:",  self.installer_config.db_user)
        self._form_field(card, "Пароль БД:",        self.installer_config.db_password, hidden=True)
        self._form_field(card, "Имя базы данных:",  self.installer_config.db_name)
        self._form_field(card, "Порт PostgreSQL:",  self.installer_config.db_port, entry_width=10)

        tk.Frame(card, bg=COLOR_BORDER, height=1).pack(fill="x", pady=16)

        info = tk.Frame(card, bg=COLOR_SURFACE_ALT, padx=14, pady=10)
        info.pack(fill="x")
        make_label(info,
            f"Контейнер:  {POSTGRES_CONTAINER_NAME}\n"
            f"Образ:      postgres:15-alpine\n"
            f"Данные:     Docker volume «pgdata» (сохраняются между перезапусками)",
            size=9, muted=True, bg=COLOR_SURFACE_ALT,
        ).pack(anchor="w")

        self._strip_log(
            f"БД: {self.installer_config.db_name.get()} @ "
            f"localhost:{self.installer_config.db_port.get()}"
        )

    def _page_admin_account(self):
        frame = self._make_page_frame()
        self._page_title(frame, "Учётная запись администратора")

        card = make_card(frame)
        card.pack(fill="both", expand=True)

        make_label(card, "Создайте первую учётную запись для входа в систему Pulse.",
                   size=9, muted=True, bg=COLOR_SURFACE).pack(anchor="w", pady=(0, 20))

        self._form_field(card, "Полное имя:",  self.installer_config.employee_full_name)
        self._form_field(card, "Email:",       self.installer_config.employee_email)
        self._form_field(card, "Пароль:",      self.installer_config.employee_password, hidden=True)
        self._form_field(card, "Должность:",   self.installer_config.employee_position)

        tk.Frame(card, bg=COLOR_BORDER, height=1).pack(fill="x", pady=16)

        hint = tk.Frame(card, bg=COLOR_SURFACE_ALT, padx=14, pady=10)
        hint.pack(fill="x")
        make_label(hint,
            "Этот аккаунт будет создан автоматически при первом запуске.\n"
            "Используйте email и пароль для входа в панель администратора.",
            size=9, muted=True, bg=COLOR_SURFACE_ALT).pack(anchor="w")

        name = self.installer_config.employee_full_name.get()
        email = self.installer_config.employee_email.get()
        if name or email:
            self._strip_log(f"Администратор: {name or '—'} <{email or '—'}>")

    def _page_options(self):
        frame = self._make_page_frame()
        self._page_title(frame, "Параметры установки")

        card = make_card(frame)
        card.pack(fill="both", expand=True)

        self._form_field(card, "Хранилище файлов:",
                         self.installer_config.storage_path, browse_dir=True)
        self._form_field(card, "HTTP порт сервера:",
                         self.installer_config.http_port, entry_width=10)

        make_label(card,
            "Хранилище задаётся относительно папки бинарника (build/bin/) или как абсолютный путь.",
            size=8, muted=True, bg=COLOR_SURFACE).pack(anchor="w", pady=(4, 0))

        tk.Frame(card, bg=COLOR_BORDER, height=1).pack(fill="x", pady=20)

        shortcut_row = tk.Frame(card, bg=COLOR_SURFACE)
        shortcut_row.pack(fill="x")
        cb_var = self.installer_config.should_create_shortcut
        tk.Checkbutton(
            shortcut_row,
            variable=cb_var,
            bg=COLOR_SURFACE, activebackground=COLOR_SURFACE,
            selectcolor=COLOR_ACCENT_GLOW, relief="flat", cursor="hand2",
        ).pack(side="left")
        make_label(shortcut_row, "Создать ярлык на рабочем столе",
                   size=10, bg=COLOR_SURFACE).pack(side="left")

        url = f"http://localhost:{self.installer_config.http_port.get()}/admin"
        make_label(card, f"  Ярлык откроет: {url}", size=8, muted=True,
                   bg=COLOR_SURFACE).pack(anchor="w", pady=(6, 0))

        self._strip_log(f"HTTP порт: {self.installer_config.http_port.get()}, хранилище: {self.installer_config.storage_path.get()}")

    def _page_install(self):
        frame = self._make_page_frame()
        frame.rowconfigure(0, weight=0)
        frame.rowconfigure(1, weight=1)

        tk.Label(
            frame, text="Установка Pulse",
            font=(FONT, 17, "bold"), fg=COLOR_TEXT, bg=COLOR_BG, anchor="w",
        ).grid(row=0, column=0, sticky="w", pady=(0, 8))

        # Full log in content area
        log_outer = tk.Frame(frame, bg=COLOR_LOG_BG, bd=0)
        log_outer.grid(row=1, column=0, sticky="nsew")
        log_outer.columnconfigure(0, weight=1)
        log_outer.rowconfigure(0, weight=1)

        self.install_log_text = tk.Text(
            log_outer,
            bg=COLOR_LOG_BG, fg=COLOR_LOG_TEXT,
            font=(MONO, 9),
            relief="flat", state="disabled", wrap="word",
            selectbackground=COLOR_ACCENT,
        )
        sb = tk.Scrollbar(log_outer, command=self.install_log_text.yview,
                          bg=COLOR_LOG_BG, troughcolor="#1e293b",
                          relief="flat", bd=0, width=8)
        self.install_log_text.configure(yscrollcommand=sb.set)
        sb.grid(row=0, column=1, sticky="ns")
        self.install_log_text.grid(row=0, column=0, sticky="nsew", padx=12, pady=10)

        # Progress bar
        prog_bg = tk.Frame(frame, bg=COLOR_BORDER, height=6)
        prog_bg.grid(row=2, column=0, sticky="ew", pady=(8, 0))
        prog_bg.grid_propagate(False)
        frame.rowconfigure(2, weight=0)

        self._progress_fill = tk.Frame(prog_bg, bg=COLOR_ACCENT, width=0, height=6)
        self._progress_fill.place(x=0, y=0, relheight=1)

        self.install_progress_var = tk.DoubleVar(value=0)
        self.install_progress_var.trace_add("write", self._on_progress_changed)

        self.install_status_label = make_label(
            frame, "Нажмите «Установить» для начала...", size=9, muted=True
        )
        self.install_status_label.grid(row=3, column=0, sticky="w", pady=(4, 0))
        frame.rowconfigure(3, weight=0)

    def _on_progress_changed(self, *_):
        if not self._progress_fill:
            return
        value     = self.install_progress_var.get()
        bar_width = self.root.winfo_width() - 64
        self._progress_fill.place(x=0, y=0, width=int(bar_width * value / 100), relheight=1)
        self.root.update_idletasks()

    def _page_done(self):
        frame = self._make_page_frame()

        card = make_card(frame, padx=48, pady=44)
        card.pack(fill="both", expand=True)

        # Success icon
        icon_frame = tk.Frame(card, bg=COLOR_SUCCESS, width=72, height=72)
        icon_frame.pack(pady=(0, 16))
        icon_frame.pack_propagate(False)
        tk.Label(icon_frame, text="\u2713",
                 font=(FONT, 36, "bold"), fg="#ffffff", bg=COLOR_SUCCESS,
                 ).place(relx=0.5, rely=0.5, anchor="center")

        tk.Label(card, text="Установка завершена!",
                 font=(FONT, 22, "bold"), fg=COLOR_TEXT, bg=COLOR_SURFACE).pack()

        admin_url = f"http://localhost:{self.installer_config.http_port.get()}/admin"

        tk.Frame(card, bg=COLOR_BORDER, height=1).pack(fill="x", pady=20)

        info_frame = tk.Frame(card, bg=COLOR_SURFACE_ALT, padx=20, pady=14)
        info_frame.pack(fill="x")
        make_label(info_frame,
            f"Панель администратора:\n{admin_url}\n\n"
            "Войдите с email и паролем, указанными при установке.\n\n"
            "Запуск:    ./start.sh   (Linux)  |  start.bat  (Windows)\n"
            "Остановка: ./stop.sh    (Linux)",
            size=10, bg=COLOR_SURFACE_ALT,
        ).pack(anchor="w")

        tk.Frame(card, bg=COLOR_BORDER, height=1).pack(fill="x", pady=20)

        RoundedButton(card, "\u2022  Открыть панель администратора",
                      lambda: webbrowser.open(admin_url),
                      padx=32, pady=14, font_size=11).pack()

        self._strip_log(f"Готово! Сервер доступен по адресу {admin_url}")

    # ── Installation runner ───────────────────────────────────────────────────

    def _start_installation(self):
        self.next_btn.config(state="disabled")
        self.back_btn.config(state="disabled")
        threading.Thread(target=self._run_installation, daemon=True).start()

    def _run_installation(self):
        installer = Installer(
            config=self.installer_config,
            sudo_runner=self.sudo_runner,
            parent_window=self.root,
            log_callback=self._log,
            progress_callback=self._set_progress,
        )
        try:
            installer.run()
            self._set_progress(100, "Установка завершена!")
            self._log("\n\u2713 Готово! Запустите: ./start.sh (Linux) или start.bat (Windows)")
            self.root.after(1800, lambda: self._show_page(len(self.pages) - 1))
        except Exception as error:
            self._log(f"\n[ОШИБКА] {error}")
            self._set_progress(self.install_progress_var.get() if self.install_progress_var else 0,
                               "Ошибка установки")
            self.root.after(0, lambda: messagebox.showerror(
                "Ошибка", f"Установка прервана:\n{error}", parent=self.root))
            self.root.after(0, lambda: self.back_btn.config(state="normal"))

    def _log(self, message: str):
        """Write to both the install page log and the persistent strip."""
        if self.install_log_text:
            try:
                self.install_log_text.config(state="normal")
                self.install_log_text.insert("end", message + "\n")
                self.install_log_text.see("end")
                self.install_log_text.config(state="disabled")
            except tk.TclError:
                pass
        self._strip_log(message)

    def _strip_log(self, message: str):
        """Write a line to the persistent log strip."""
        if not self._log_strip_text:
            return
        try:
            self._log_strip_text.config(state="normal")
            self._log_strip_text.insert("end", message + "\n")
            self._log_strip_text.see("end")
            self._log_strip_text.config(state="disabled")
        except tk.TclError:
            pass
        self.root.update_idletasks()

    def _set_progress(self, value: float, status: str = ""):
        if self.install_progress_var:
            self.install_progress_var.set(value)
        if status and self.install_status_label:
            self.install_status_label.config(text=status)
        self._strip_log(f"  [{int(value):3d}%] {status}" if status else f"  [{int(value):3d}%]")
        self.root.update_idletasks()

    # ── Pulse animation ───────────────────────────────────────────────────────

    def _animate_pulse(self):
        if not self._logo_box:
            return
        # Smooth sine-wave interpolation between accent and light accent
        t = (1.0 + math.sin(self._pulse_phase)) / 2.0
        r = int(0x02 + (0x38 - 0x02) * t)
        g = int(0x84 + (0xbd - 0x84) * t)
        b = int(0xc7 + (0xf8 - 0xc7) * t)
        color = f"#{r:02x}{g:02x}{b:02x}"
        try:
            self._logo_box.config(bg=color)
            for w in self._logo_box.winfo_children():
                w.config(bg=color)
        except tk.TclError:
            pass
        self._pulse_phase = (self._pulse_phase + 0.08) % (2 * math.pi)
        self.root.after(40, self._animate_pulse)

    # ── UI helpers ────────────────────────────────────────────────────────────

    def _make_page_frame(self) -> tk.Frame:
        frame = tk.Frame(self.content_frame, bg=COLOR_BG)
        frame.grid(row=0, column=0, sticky="nsew")
        frame.columnconfigure(0, weight=1)
        return frame

    def _page_title(self, parent, text: str):
        tk.Label(
            parent, text=text,
            font=(FONT, 17, "bold"), fg=COLOR_TEXT, bg=COLOR_BG, anchor="w",
        ).pack(anchor="w", pady=(0, 14))

    def _form_field(self, parent, label: str, variable: tk.StringVar,
                    hidden: bool = False, entry_width: int = 34,
                    browse_dir: bool = False):
        row = tk.Frame(parent, bg=COLOR_SURFACE)
        row.pack(fill="x", pady=7)
        tk.Label(row, text=label, font=(FONT, 9), fg=COLOR_TEXT_MUTED,
                 bg=COLOR_SURFACE, width=22, anchor="w").pack(side="left")
        entry = make_entry(row, variable, show="\u2022" if hidden else "", width=entry_width)
        entry.pack(side="left")
        if browse_dir:
            def browse():
                path = filedialog.askdirectory(parent=self.root)
                if path:
                    variable.set(path)
            RoundedButton(row, "...", browse, secondary=True,
                          padx=14, pady=6, font_weight="normal").pack(side="left", padx=(8, 0))

    def _prereq_row(self, parent, label: str, is_ok: bool, required: bool, hint: str):
        row = tk.Frame(parent, bg=COLOR_SURFACE)
        row.pack(fill="x", pady=5)

        color = COLOR_SUCCESS if is_ok else (COLOR_DANGER if required else COLOR_TEXT_MUTED)
        icon  = "\u25cf"
        tk.Label(row, text=icon, font=(FONT, 13), fg=color,
                 bg=COLOR_SURFACE, width=3).pack(side="left")
        tk.Label(row, text=label, font=(FONT, 10, "bold" if required else "normal"),
                 fg=COLOR_TEXT, bg=COLOR_SURFACE).pack(side="left")
        status = "Установлен" if is_ok else ("Не найден" if required else hint)
        tk.Label(row, text=status, font=(FONT, 9),
                 fg=color, bg=COLOR_SURFACE).pack(side="right", padx=(0, 4))

    def _center_window(self):
        self.root.update_idletasks()
        sw = self.root.winfo_screenwidth()
        sh = self.root.winfo_screenheight()
        x  = (sw - WINDOW_WIDTH)  // 2
        y  = (sh - WINDOW_HEIGHT) // 2
        self.root.geometry(f"{WINDOW_WIDTH}x{WINDOW_HEIGHT}+{x}+{y}")

# ─── Entry point ──────────────────────────────────────────────────────────────

if __name__ == "__main__":
    WizardApp().run()
