@echo off
setlocal DisableDelayedExpansion
rem Opens the launcher: finds your discs, builds the game from them once, then starts it. "Play DW4 Complete Edition.cmd" starts the game without it.
if not exist "%~dp0native\launcher\launcher.ps1" (
  echo.
  echo   The rest of the files is missing here. Unpack the whole zip file first:
  echo   right-click it, choose "Extract All", and start this file from the new folder.
  echo.
  pause
  exit /b 1
)
start "" /min powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%~dp0native\launcher\launcher.ps1" %*
