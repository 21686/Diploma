#Requires -Version 5.0
# Pulse Corporate System — Windows Installer
# Usage: Right-click → "Run with PowerShell"  OR
#        powershell -ExecutionPolicy Bypass -File install_windows.ps1

param()

$ErrorActionPreference = "Continue"
$ScriptDir  = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectDir = Split-Path -Parent $ScriptDir
$InstallDir = Join-Path $env:LOCALAPPDATA "Pulse"
$SetupPort  = 50500
$SetupUrl   = "http://localhost:$SetupPort"
$AdminUrl   = "http://localhost:50501/admin"

# ── Banner ─────────────────────────────────────────────────────────────────────
Write-Host ""
Write-Host "╔══════════════════════════════════════════════════════════╗"
Write-Host "║         Pulse Corporate System — Установщик              ║"
Write-Host "╚══════════════════════════════════════════════════════════╝"
Write-Host ""

# ── Step 1: Python 3 ───────────────────────────────────────────────────────────
Write-Host "[1/4] Проверка Python 3..."

$python = $null
foreach ($cmd in @("python", "python3", "py")) {
    try {
        $ver = & $cmd --version 2>&1
        if ("$ver" -match "Python 3") { $python = $cmd; Write-Host "  $ver"; break }
    } catch {}
}

if (-not $python) {
    Write-Host "  Python 3 не найден." -ForegroundColor Yellow
    Start-Process "https://www.python.org/downloads/"
    Write-Host "  Установите Python 3.9+ с опцией 'Add Python to PATH' и нажмите Enter."
    Read-Host "  [Enter]"
    foreach ($cmd in @("python", "python3", "py")) {
        try {
            $ver = & $cmd --version 2>&1
            if ("$ver" -match "Python 3") { $python = $cmd; break }
        } catch {}
    }
    if (-not $python) {
        Write-Host "  ОШИБКА: Python 3 не найден после установки." -ForegroundColor Red
        Read-Host "Нажмите Enter для выхода"; exit 1
    }
}

# ── Step 2: Docker Desktop ─────────────────────────────────────────────────────
Write-Host "[2/4] Проверка Docker..."

function Test-DockerRunning {
    try { & docker version 2>&1 | Out-Null; return ($LASTEXITCODE -eq 0) } catch { return $false }
}

if (-not (Test-DockerRunning)) {
    Write-Host "  Docker Desktop не найден или не запущен." -ForegroundColor Yellow
    Start-Process "https://www.docker.com/products/docker-desktop"
    Write-Host "  Установите Docker Desktop и запустите его (ждите иконку в трее), затем нажмите Enter."
    Read-Host "  [Enter]"
    if (-not (Test-DockerRunning)) {
        Write-Host "  ОШИБКА: Docker недоступен." -ForegroundColor Red
        Read-Host "Нажмите Enter для выхода"; exit 1
    }
}
$dockerVer = & docker version --format "{{.Server.Version}}" 2>&1
Write-Host "  Docker: $dockerVer"

# ── Step 3: Copy files to install directory ────────────────────────────────────
Write-Host "[3/4] Копирование файлов в $InstallDir..."
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null

# Copy packaging dir
Copy-Item -Path (Join-Path $ProjectDir "packaging\*") -Destination $InstallDir -Recurse -Force

# Copy server binary
$BinDir = Join-Path $InstallDir "bin"
New-Item -ItemType Directory -Force -Path $BinDir | Out-Null
$ServerSrc = Join-Path $ScriptDir "server"
if (Test-Path $ServerSrc) {
    Copy-Item $ServerSrc (Join-Path $BinDir "server") -Force
}

# Copy admin panel, sql, Dockerfile.server
$AdminSrc = Join-Path $ProjectDir "server\admin"
if (Test-Path $AdminSrc) {
    Copy-Item $AdminSrc (Join-Path $InstallDir "admin") -Recurse -Force
}
$SqlSrc = Join-Path $ProjectDir "sql"
if (Test-Path $SqlSrc) {
    Copy-Item $SqlSrc (Join-Path $InstallDir "sql") -Recurse -Force
}
$DockerfileSrc = Join-Path $ProjectDir "Dockerfile.server"
if (Test-Path $DockerfileSrc) {
    Copy-Item $DockerfileSrc (Join-Path $InstallDir "Dockerfile.server") -Force
}

# Create required directories
foreach ($sub in @("storage\Общее", "storage\Вложения", "backups", "pgdata")) {
    New-Item -ItemType Directory -Force -Path (Join-Path $InstallDir $sub) | Out-Null
}

Write-Host "  Файлы скопированы в $InstallDir"

# ── Step 4: Launch setup wizard ───────────────────────────────────────────────
Write-Host "[4/4] Запуск мастера настройки..."
$SetupPy = Join-Path $InstallDir "setup.py"

if (-not (Test-Path $SetupPy)) {
    Write-Host "  ОШИБКА: setup.py не найден: $SetupPy" -ForegroundColor Red
    Read-Host "Нажмите Enter для выхода"; exit 1
}

$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName         = $python
$psi.Arguments        = "`"$SetupPy`""
$psi.WorkingDirectory = $InstallDir
$psi.WindowStyle      = [System.Diagnostics.ProcessWindowStyle]::Minimized
$psi.UseShellExecute  = $true
[System.Diagnostics.Process]::Start($psi) | Out-Null

# Wait for wizard
Write-Host "  Ожидание готовности мастера настройки..."
$started = $false
for ($i = 0; $i -lt 20; $i++) {
    Start-Sleep -Seconds 1
    try {
        $resp = Invoke-WebRequest -Uri "$SetupUrl/api/status" -UseBasicParsing -TimeoutSec 2 -ErrorAction SilentlyContinue
        if ($resp.StatusCode -eq 200) { $started = $true; break }
    } catch {}
}

Start-Process $SetupUrl

Write-Host ""
Write-Host "╔══════════════════════════════════════════════════════════╗"
Write-Host "║  Мастер настройки: $SetupUrl              ║"
Write-Host "╚══════════════════════════════════════════════════════════╝"
Write-Host ""
Write-Host "Заполните форму в браузере и нажмите «Установить»."
Write-Host "После завершения установки ярлык появится на рабочем столе"
Write-Host "и в меню Пуск как «Pulse — Администратор»."
Write-Host ""

# ── Wait for INSTALL_COMPLETE event from setup.py, then finalize shortcuts ─────
Write-Host "Ожидание завершения установки (можно оставить это окно открытым)..."

$installDone = $false
$maxWait = 600  # 10 minutes
for ($i = 0; $i -lt $maxWait; $i++) {
    Start-Sleep -Seconds 2
    try {
        $st = Invoke-WebRequest -Uri "$SetupUrl/api/status" -UseBasicParsing -TimeoutSec 3 -ErrorAction SilentlyContinue
        if ($st.StatusCode -eq 200) {
            $stData = $st.Content | ConvertFrom-Json
            if ($stData.configured -eq $true -and $stData.server_running -eq $true) {
                $installDone = $true
                break
            }
        }
    } catch {}
}

if ($installDone) {
    # Create desktop shortcut (.url file — no COM required)
    $urlContent = "[InternetShortcut]`nURL=$AdminUrl`n"
    $shortcutName = "Pulse — Администратор.url"

    $desktop = [Environment]::GetFolderPath("Desktop")
    try {
        [System.IO.File]::WriteAllText((Join-Path $desktop $shortcutName), $urlContent, [System.Text.Encoding]::UTF8)
        Write-Host "Ярлык создан на рабочем столе." -ForegroundColor Green
    } catch {
        Write-Host "Предупреждение: не удалось создать ярлык на рабочем столе." -ForegroundColor Yellow
    }

    $startMenu = Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs"
    try {
        New-Item -ItemType Directory -Force -Path $startMenu | Out-Null
        [System.IO.File]::WriteAllText((Join-Path $startMenu $shortcutName), $urlContent, [System.Text.Encoding]::UTF8)
        Write-Host "Приложение добавлено в меню Пуск." -ForegroundColor Green
    } catch {
        Write-Host "Предупреждение: не удалось добавить в меню Пуск." -ForegroundColor Yellow
    }

    Write-Host ""
    Write-Host "Установка завершена!" -ForegroundColor Green
    Write-Host "Откройте: $AdminUrl"
    Start-Process $AdminUrl
} else {
    Write-Host ""
    Write-Host "Установщик закрыт. Мастер настройки продолжает работу в фоне." -ForegroundColor Yellow
    Write-Host "Ярлыки будут созданы автоматически после завершения настройки."
}

Read-Host "`nНажмите Enter для выхода"
