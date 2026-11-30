# Builds explorer-dim-chrome.wh.cpp, the single file Windhawk needs, from src/.
#
#   .\build.ps1            build only
#   .\build.ps1 -Compile   also test-compile with Windhawk's bundled compiler
param([switch]$Compile)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$src = Join-Path $root 'src'

# Order matters: each part may use what the earlier ones define.
$parts = @(
    'header.inc.cpp',        # metadata, readme, settings
    'prelude.inc.cpp',       # includes and shared helpers
    'dimchrome.inc.cpp',     # Win32 dimming + window frames
    'xaml_tap.inc.cpp',      # generic XAML attach (TAP)
    'explorer_xaml.inc.cpp', # File Explorer header styling (WinUI 3)
    'taskbar_xaml.inc.cpp',  # taskbar styling (system XAML) + shared hooks
    'tray.inc.cpp',          # taskbar tray icon layout
    'main.inc.cpp'           # Wh_Mod* entry points
)

$out = ($parts | ForEach-Object { [IO.File]::ReadAllText((Join-Path $src $_)) -replace "`r`n", "`n" }) -join ''
$outPath = Join-Path $root 'explorer-dim-chrome.wh.cpp'
[IO.File]::WriteAllText($outPath, $out, (New-Object Text.UTF8Encoding $false))
Write-Output "Wrote $outPath ($([Math]::Round($out.Length / 1KB)) KB, $(($out -split "`n").Count) lines)"

if ($Compile) {
    $c = "$env:ProgramFiles\Windhawk\Compiler"
    $engineLib = Get-ChildItem "$env:ProgramFiles\Windhawk\Engine" -Directory | Sort-Object Name -Descending | Select-Object -First 1
    $flags = Get-Content "$c\compile_flags.txt" | Where-Object { $_ -ne '-DWH_EDITING' }
    $libs = (Select-String -Path $outPath -Pattern '^// @compilerOptions\s+(.*)$').Matches[0].Groups[1].Value -split '\s+'
    $dll = Join-Path $env:TEMP 'explorer-dim-chrome-test.dll'
    $log = Join-Path $env:TEMP 'explorer-dim-chrome-compile.txt'
    # Windhawk defines WH_MOD_ID / WH_MOD_VERSION itself when it compiles a mod.
    $cmd = "`"$c\bin\clang++.exe`" $($flags -join ' ') `"-DWH_MOD_ID=L\`"explorer-dim-chrome\`"`" " +
           "`"-DWH_MOD_VERSION=L\`"test\`"`" -I `"$c\include`" -O2 -shared `"$outPath`" -o `"$dll`" " +
           "-L `"$($engineLib.FullName)\64`" -lwindhawk -Wl,--export-all-symbols $($libs -join ' ') > `"$log`" 2>&1"
    cmd /c $cmd
    if ($LASTEXITCODE -ne 0) {
        Select-String -Path $log -Pattern 'error' | Select-Object -First 30 | ForEach-Object { $_.Line }
        throw "Compile failed ($LASTEXITCODE), full log: $log"
    }
    Write-Output "Test compile OK"
}
