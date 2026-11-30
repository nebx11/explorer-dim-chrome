# Installs Windhawk (if needed) and the Explorer Dim Chrome mod with saved settings.
# Run Install.cmd, or right-click this file > Run with PowerShell.
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot

# --- elevate (Windhawk's mod list lives in HKLM and ProgramData) ---------------
$admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $admin) {
    Start-Process powershell.exe -Verb RunAs -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`""
    exit
}

function Step($msg) { Write-Host "`n== $msg" -ForegroundColor Cyan }
function Find-Windhawk {
    $p = Join-Path $env:ProgramFiles 'Windhawk\windhawk.exe'
    if (Test-Path $p) { return $p }
    return $null
}

try {
    # --- 1. Windhawk ----------------------------------------------------------------
    Step 'Windhawk'
    $wh = Find-Windhawk
    if ($wh) {
        Write-Host "Already installed: $wh"
    } else {
        $setup = Join-Path $here 'windhawk_setup.exe'
        if (Test-Path $setup) {
            Write-Host 'Installing from windhawk_setup.exe ...'
            Start-Process $setup -ArgumentList '/S' -Wait
        } elseif (Get-Command winget -ErrorAction SilentlyContinue) {
            Write-Host 'Installing with winget (RamenSoftware.Windhawk) ...'
            winget install --id RamenSoftware.Windhawk -e --silent --accept-source-agreements --accept-package-agreements
        } else {
            throw 'Windhawk is not installed and winget is unavailable. Install it from https://windhawk.net, or put windhawk_setup.exe next to this script, then run again.'
        }
        $wh = Find-Windhawk
        if (-not $wh) { throw 'Windhawk installation did not complete.' }
        Write-Host "Installed: $wh"
    }

    # Windhawk's data folder (mods, sources) comes from windhawk.ini.
    $ini = Get-Content (Join-Path (Split-Path $wh) 'windhawk.ini') -ErrorAction SilentlyContinue
    $dataPath = ($ini | Select-String '^AppDataPath=(.*)$' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Select-Object -First 1)
    if (-not $dataPath) { $dataPath = '%ProgramData%\Windhawk' }
    $dataPath = [Environment]::ExpandEnvironmentVariables($dataPath)

    # --- 2. Mod files ---------------------------------------------------------------
    Step 'Explorer Dim Chrome mod'
    $modDir = Join-Path $here 'mod'
    $dll = Get-ChildItem $modDir -Filter 'local@explorer-dim-chrome_*.dll' | Select-Object -First 1
    if (-not $dll) { throw 'mod DLL missing from the package.' }
    $engineMods = Join-Path $dataPath 'Engine\Mods\64'
    $sources = Join-Path $dataPath 'ModsSource'
    New-Item -ItemType Directory -Force $engineMods, $sources | Out-Null
    # Windhawk may already have this exact build loaded (re-running the installer).
    $target = Join-Path $engineMods $dll.Name
    if (-not (Test-Path $target) -or
        (Get-FileHash $target).Hash -ne (Get-FileHash $dll.FullName).Hash) {
        Copy-Item $dll.FullName $engineMods -Force
    }
    Copy-Item (Join-Path $modDir 'local@explorer-dim-chrome.wh.cpp') $sources -Force
    Write-Host "Copied $($dll.Name) and its source to $dataPath"

    # Mod registration + saved settings.
    # reg.exe reports success on stderr, so run it as a separate process.
    $regFile = Join-Path $modDir 'explorer-dim-chrome.reg'
    $p = Start-Process reg.exe -ArgumentList "import `"$regFile`"" -Wait -PassThru -WindowStyle Hidden
    if ($p.ExitCode -ne 0) { throw "Importing mod settings failed (reg.exe exit code $($p.ExitCode))." }
    Write-Host 'Registered the mod with your saved settings.'

    # Mods this one replaces would fight over the same UI: turn them off if present.
    $modsKey = 'HKLM:\SOFTWARE\Windhawk\Engine\Mods'
    foreach ($id in 'windows-11-file-explorer-styler', 'windows-11-taskbar-styler',
                    'windows-11-start-menu-styler', 'taskbar-notification-icon-spacing') {
        if (Test-Path "$modsKey\$id") {
            Set-ItemProperty "$modsKey\$id" -Name Disabled -Value 1 -Type DWord
            Write-Host "Disabled conflicting mod: $id"
        }
    }

    # --- 3. Restart Windhawk and the shell -------------------------------------------
    Step 'Restarting Windhawk and Explorer'
    Start-Process $wh -ArgumentList '-restart -tray-only'
    Start-Sleep -Seconds 4
    # Explorer restarts itself as the signed-in user; Start and Search reload on demand.
    Stop-Process -Name explorer -Force -ErrorAction SilentlyContinue
    Stop-Process -Name StartMenuExperienceHost, SearchHost, ShellExperienceHost, ShellHost -Force -ErrorAction SilentlyContinue
    Start-Sleep -Seconds 3

    Write-Host "`nDone. Explorer Dim Chrome is installed and enabled." -ForegroundColor Green
    Write-Host 'If nothing changed, open Windhawk > Explorer Dim Chrome > Details > Edit > Compile Mod (rebuilds it for your Windhawk version).'
} catch {
    Write-Host "`nInstall failed: $($_.Exception.Message)" -ForegroundColor Red
}

Read-Host "`nPress Enter to close"
