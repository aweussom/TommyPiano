@echo off
setlocal
cd /d "%~dp0"
set "TEMP=%~dp0.tmp"
set "TMP=%~dp0.tmp"
if not exist ".tmp\" mkdir ".tmp"
if not exist "build\piano.exe" (
  echo Run build.ps1 first.
  pause
  exit /b 1
)
"build\piano.exe" live %*
if errorlevel 1 pause
