# Builds the game from the discs in native\discs.txt. The launcher runs this and reads what it prints (setup.py says what the lines mean).
# It can be stopped and started again at any time. Without the launcher:
#
#   powershell -ExecutionPolicy Bypass -File native\launcher\build.ps1
$native = Split-Path -Parent $PSScriptRoot
$engine = Join-Path $native 'ps2-native-recomp'
[Console]::OutputEncoding = New-Object Text.UTF8Encoding $false
try { (Get-Process -Id $PID).PriorityClass = 'BelowNormal' } catch { }  # everything started from here gets it too, so the PC stays usable

$python = Join-Path $engine 'tools\portable\python\python.exe'
if ((Test-Path -LiteralPath $python) -and (Test-Path -LiteralPath (Join-Path $engine 'ready'))) {  # the download: everything is in it
    & $python -I -X utf8 (Join-Path $native 'setup.py')
    exit $LASTEXITCODE
}
# the source code alone: a PC with Git for Windows, CMake, Ninja, Python and llvm-mingw (native/env.sh finds them)
$git = if (Test-Path -LiteralPath (Join-Path $native 'local.sh')) { Get-Command git.exe -ErrorAction SilentlyContinue | Select-Object -First 1 }
$folder = if ($git) { Split-Path -Parent $git.Source }  # Git\cmd or Git\mingw64\bin
while ($folder -and -not (Test-Path -LiteralPath (Join-Path $folder 'bin\bash.exe'))) { $folder = Split-Path -Parent $folder }
if (-not $folder) { Write-Output 'This is only the source code. The game needs the ready-made zip file from the "Releases" page of the project.'; exit 1 }
& (Join-Path $folder 'bin\bash.exe') (Join-Path $native 'setup.sh').Replace('\', '/')
exit $LASTEXITCODE
