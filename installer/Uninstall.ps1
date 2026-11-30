# Removes the Explorer Dim Chrome mod from Windhawk (Windhawk itself stays installed).
$ErrorActionPreference = 'Stop'
$admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $admin) {
    Start-Process powershell.exe -Verb RunAs -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`""
    exit
}

try {
    $wh = Join-Path $env:ProgramFiles 'Windhawk\windhawk.exe'
    $ini = Get-Content (Join-Path (Split-Path $wh) 'windhawk.ini') -ErrorAction SilentlyContinue
    $dataPath = ($ini | Select-String '^AppDataPath=(.*)$' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Select-Object -First 1)
    if (-not $dataPath) { $dataPath = '%ProgramData%\Windhawk' }
    $dataPath = [Environment]::ExpandEnvironmentVariables($dataPath)

    $key = 'HKLM:\SOFTWARE\Windhawk\Engine\Mods\local@explorer-dim-chrome'
    if (Test-Path $key) { Remove-Item $key -Recurse -Force; Write-Host 'Unregistered the mod.' }
    if (Test-Path $wh) { Start-Process $wh -ArgumentList '-restart -tray-only'; Start-Sleep -Seconds 4 }

    Get-ChildItem (Join-Path $dataPath 'Engine\Mods\64') -Filter 'local@explorer-dim-chrome_*.dll' -ErrorAction SilentlyContinue |
        ForEach-Object { Remove-Item $_.FullName -Force -ErrorAction SilentlyContinue }
    Remove-Item (Join-Path $dataPath 'ModsSource\local@explorer-dim-chrome.wh.cpp') -Force -ErrorAction SilentlyContinue

    Stop-Process -Name explorer -Force -ErrorAction SilentlyContinue
    Stop-Process -Name StartMenuExperienceHost, SearchHost, ShellExperienceHost, ShellHost -Force -ErrorAction SilentlyContinue
    Write-Host "`nExplorer Dim Chrome removed." -ForegroundColor Green
} catch {
    Write-Host "`nUninstall failed: $($_.Exception.Message)" -ForegroundColor Red
}
Read-Host "`nPress Enter to close"
