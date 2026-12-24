@echo off
rem Dynasty Warriors 4 + Xtreme Legends + Empires, recompiled. View distance, soldiers, 16:9 and field of view: Option, GRAPHICS in the game; squads: Option, SETTINGS. F5 saves, F8 loads, F11 is full screen; other keys: native\saves\keys.ini.
setlocal DisableDelayedExpansion
chcp 65001 > nul
cd /d "%~dp0"
set "PORT=%~dp0native\ps2-native-recomp"
set "PS2_WINDOW_TITLE=Dynasty Warriors 4 Complete Edition"
rem All of the game's code is in the build, so nothing is translated ahead of time while playing; code that turns out to be missing still is.
set "PS2_EE_LIVE_BG=0"
rem Full speed also while another window is in front, and two helper threads for the drawing (measured: about twice as fast with big armies).
set "PS2_QOS=1"
set "PS2_TILE_THREAD=1"
set "PS2_GPU_SUBMIT_THREAD=1"
rem Vector programs the game has not met before are kept here; native\port.sh compiles them, which makes the game faster.
set "PS2_VU_RECORD=%PORT%\games\dw4ce\vu1"
set "PS2_VU0_RECORD=%PORT%\games\dw4ce\vu0"
if not exist "%PORT%\build\native-dw4ce\ps2run.exe" (
  rem not set up yet: the launcher does that
  call "%~dp0Dynasty Warriors 4 Complete Edition.cmd"
  exit /b
)
rem Where the discs are: native\discs.txt, written by the setup. Beside this file they are found as well.
set "XL=%~dp0Dynasty Warriors 4 - Xtreme Legends (USA).iso"
set "EMPIRES=%~dp0Dynasty Warriors 4 - Empires (USA).iso"
if exist "%~dp0native\discs.txt" for /f "usebackq tokens=1* delims==" %%a in ("%~dp0native\discs.txt") do set "%%a=%%b"
if not exist "%XL%" set "GONE=%XL%" & goto gone
rem The disc of Dynasty Warriors 4 itself is not needed: all of it is on the one of Xtreme Legends.
rem EMPIRE MODE in the main menu needs the disc of Empires; without it the game is Dynasty Warriors 4 and Xtreme Legends.
set "THIRD="
if exist "%EMPIRES%" set THIRD=--third-disc "%EMPIRES%"
if not exist "%~dp0native\saves" mkdir "%~dp0native\saves"
start "" "%PORT%\build\native-dw4ce\ps2run.exe" "%PORT%\games\dw4ce\core.elf" --window --disc "%XL%" %THIRD% --game-dir "%PORT%\games\dw4ce" --memcard "%~dp0native\saves\dw4ce.ps2" %*
exit /b 0

:gone
echo This disc image is not there any more:
echo   "%GONE%"
echo Put it back, or run the setup again to say where it is now.
pause
exit /b 1
