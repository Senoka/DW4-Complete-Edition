@echo off
rem Dynasty Warriors 4 + Xtreme Legends + Empires, recompiled. View distance, soldiers, 16:9 and field of view: Option, GRAPHICS in the game; squads: Option, SETTINGS. F5 saves, F8 loads, F11 is full screen; other keys: native\saves\keys.ini.
setlocal DisableDelayedExpansion
chcp 65001 > nul
cd /d "%~dp0"
set "PORT=%~dp0native\ps2-native-recomp"
rem RecompLauncher (recomplauncher.json) makes the game with this file too: --prepare --game=<disc> [--empires=<disc>], no window, no question.
if /i "%~1"=="--prepare" goto prepare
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
if not exist "%PORT%\build\native-dw4ce\DW4CompleteEdition.exe" (
  rem not set up yet: the launcher does that
  call "%~dp0Dynasty Warriors 4 Complete Edition.cmd"
  exit /b
)
rem Where the discs are: native\discs.txt, written by the setup. Beside this file they are found as well.
set "XL=%~dp0Dynasty Warriors 4 - Xtreme Legends (USA).iso"
set "EMPIRES=%~dp0Dynasty Warriors 4 - Empires (USA).iso"
if exist "%~dp0native\discs.txt" for /f "usebackq tokens=1* delims==" %%a in ("%~dp0native\discs.txt") do set "%%a=%%b"
rem What the player picked in RecompLauncher. (A .chd has become an .iso in the setup, and discs.txt says where.)
for %%d in ("%DW4_DISC%") do if /i "%%~xd"==".iso" set "XL=%DW4_DISC%"
for %%d in ("%DW4_DISC_EMPIRES%") do if /i "%%~xd"==".iso" set "EMPIRES=%DW4_DISC_EMPIRES%"
if not exist "%XL%" set "GONE=%XL%" & goto gone
rem The disc of Dynasty Warriors 4 itself is not needed: all of it is on the one of Xtreme Legends.
rem EMPIRE MODE in the main menu needs the disc of Empires; without it the game is Dynasty Warriors 4 and Xtreme Legends.
set "THIRD="
if exist "%EMPIRES%" set THIRD=--third-disc "%EMPIRES%"
rem Saves and settings: native\saves, or the folder RecompLauncher keeps for the game.
set "SAVES=%~dp0native\saves"
if defined RECOMPLAUNCHER_DATA set "SAVES=%RECOMPLAUNCHER_DATA%\saves"
if not exist "%SAVES%" mkdir "%SAVES%"
set "FULL="
if /i "%RECOMPLAUNCHER_MODE%"=="bigpicture" set "FULL=--fullscreen"
start "" "%PORT%\build\native-dw4ce\DW4CompleteEdition.exe" "%PORT%\games\dw4ce\core.elf" --window --disc "%XL%" %THIRD% --game-dir "%PORT%\games\dw4ce" --memcard "%SAVES%\dw4ce.ps2" %FULL% %*
exit /b 0

:prepare
"%PORT%\tools\portable\python\python.exe" -I -X utf8 "%~dp0native\setup.py" %*
exit /b %ERRORLEVEL%

:gone
echo This disc image is not there any more:
echo   "%GONE%"
echo Put it back, or run the setup again to say where it is now.
if not defined RECOMPLAUNCHER pause
exit /b 1
