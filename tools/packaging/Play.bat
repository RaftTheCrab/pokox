@echo off
setlocal
rem PokoX launcher: starts the demo window with no flags.
rem The demo window defaults to wss://raftthecrab-pokox.hf.space.
set "POKO_EXE=%~dp0pokox_demo_window.exe"
if not exist "%POKO_EXE%" (
  echo PokoX could not start: pokox_demo_window.exe is missing.
  echo Extract the full PokoX-Win64.zip first, then double-click Play.bat.
  pause
  exit /b 1
)
cd /d "%~dp0"
start "" "%POKO_EXE%"
endlocal
