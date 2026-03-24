# Pulse Corporate System — Windows Installer
# Usage: double-click install.cmd  OR
#        powershell -ExecutionPolicy Bypass -File install.ps1
param()
$ErrorActionPreference = "Stop"
try {
$ScriptDir  = Split-Path -Parent $MyInvocation.MyCommand.Path
$DataDir    = Join-Path $ScriptDir "pulse"
$InstallDir = Join-Path $env:LOCALAPPDATA "Pulse"
$SetupPort  = 50500
$SetupUrl   = "http://localhost:$SetupPort"
$AdminUrl   = "http://localhost:50501/admin"

Write-Host ""
Write-Host "╔══════════════════════════════════════════════════════════╗"
Write-Host "║         Pulse Corporate System — Установщик              ║"
Write-Host "╚══════════════════════════════════════════════════════════╝"
Write-Host ""

# [1/4] Python 3
Write-Host "[1/4] Проверка Python 3..."
$python = $null
foreach ($cmd in @("python","python3","py")) {
    try { $v = & $cmd --version 2>&1; if ("$v" -match "Python 3") { $python=$cmd; Write-Host "  $v"; break } } catch {}
}
if (-not $python) {
    Write-Host "  Python 3 не найден." -ForegroundColor Yellow
    Start-Process "https://www.python.org/downloads/"
    Write-Host "  Установите Python 3.9+ с опцией 'Add Python to PATH' и нажмите Enter."
    Read-Host "  [Enter]"
    foreach ($cmd in @("python","python3","py")) {
        try { $v = & $cmd --version 2>&1; if ("$v" -match "Python 3") { $python=$cmd; break } } catch {}
    }
    if (-not $python) { Write-Host "  ОШИБКА: Python не найден." -ForegroundColor Red; Read-Host; exit 1 }
}

# [2/4] Docker Desktop
Write-Host "[2/4] Проверка Docker..."
function Test-Docker { try { & docker version 2>&1|Out-Null; return ($LASTEXITCODE -eq 0) } catch { return $false } }
if (-not (Test-Docker)) {
    Write-Host "  Docker Desktop не найден или не запущен." -ForegroundColor Yellow
    Start-Process "https://www.docker.com/products/docker-desktop"
    Write-Host "  Установите Docker Desktop, запустите его (ждите иконку в трее) и нажмите Enter."
    Read-Host "  [Enter]"
    if (-not (Test-Docker)) { Write-Host "  ОШИБКА: Docker недоступен." -ForegroundColor Red; Read-Host; exit 1 }
}
Write-Host "  Docker: $(& docker version --format '{{.Server.Version}}' 2>&1)"

# [3/4] Копирование файлов
Write-Host "[3/4] Копирование файлов в $InstallDir..."
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
Copy-Item -Path "$DataDir\*" -Destination $InstallDir -Recurse -Force
foreach ($sub in @("storage\Общее","storage\Вложения","backups","pgdata")) {
    New-Item -ItemType Directory -Force -Path (Join-Path $InstallDir $sub) | Out-Null
}
Write-Host "  Готово."

# [4/4] Мастер настройки
Write-Host "[4/4] Запуск мастера настройки..."
$SetupPy = Join-Path $InstallDir "setup.py"
if (-not (Test-Path $SetupPy)) { Write-Host "  ОШИБКА: setup.py не найден." -ForegroundColor Red; Read-Host; exit 1 }

$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName=$python; $psi.Arguments="`"$SetupPy`""
$psi.WorkingDirectory=$InstallDir
$psi.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Minimized
$psi.UseShellExecute=$true
[System.Diagnostics.Process]::Start($psi) | Out-Null

Write-Host "  Ожидание готовности мастера настройки..."
for ($i=0; $i -lt 20; $i++) {
    Start-Sleep -Seconds 1
    try { $r=Invoke-WebRequest -Uri "$SetupUrl/api/status" -UseBasicParsing -TimeoutSec 2 -EA SilentlyContinue; if($r.StatusCode -eq 200){break} } catch {}
}
Start-Process $SetupUrl

Write-Host ""
Write-Host "╔══════════════════════════════════════════════════════════╗"
Write-Host "║  Мастер настройки: $SetupUrl              ║"
Write-Host "╚══════════════════════════════════════════════════════════╝"
Write-Host ""
Write-Host "Заполните форму в браузере и нажмите «Установить»." -ForegroundColor Cyan
Write-Host "После завершения установки ярлык автоматически появится на рабочем столе." -ForegroundColor Cyan
Write-Host ""
Write-Host "Это окно можно закрыть." -ForegroundColor Gray
Read-Host "`nНажмите Enter для выхода"
} catch {
    Write-Host ""
    Write-Host "ОШИБКА: $_" -ForegroundColor Red
    Read-Host "Нажмите Enter для выхода"
    exit 1
}
