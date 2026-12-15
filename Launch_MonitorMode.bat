@echo off
rem Opens the project with the headset and controllers tracked while the picture stays on your monitor.
rem Start SteamVR first, and close any editor that already has this project open.
setlocal
set "EXE=Engine\Binaries\Win64\UnrealEditor.exe"
if not defined UE set "UE="
for /f "tokens=2,*" %%a in ('reg query "HKLM\SOFTWARE\EpicGames\Unreal Engine\5.9" /v InstalledDirectory 2^>nul ^| %SystemRoot%\System32\find.exe "InstalledDirectory"') do if exist "%%b\%EXE%" set "UE=%%b"
if not defined UE for /f "tokens=2,*" %%a in ('reg query "HKCU\Software\Epic Games\Unreal Engine\Builds" /v 5.9 2^>nul ^| %SystemRoot%\System32\find.exe "REG_SZ"') do if exist "%%b\%EXE%" set "UE=%%b"
if not defined UE for %%d in (C D E F G) do if not defined UE (
  if exist "%%d:\Program Files\Epic Games\UE_5.9\%EXE%" set "UE=%%d:\Program Files\Epic Games\UE_5.9"
  if not defined UE if exist "%%d:\Epic Games\UE_5.9\%EXE%" set "UE=%%d:\Epic Games\UE_5.9"
)
if not defined UE (
  echo Unreal Engine 5.9 was not found. If it is installed somewhere unusual, add this line near the top of this file:
  echo   set "UE=X:\Your\Folder\UE_5.9"
  pause
  exit /b 1
)
if /i "%~1"=="--where" (echo %UE%& exit /b 0)
start "" "%UE%\%EXE%" "%~dp0VRPuppeteer.uproject" -xrtrackingonly
