@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\install-quest.ps1" -Launch %*
if errorlevel 1 (
  echo.
  echo LINK Quest installation failed. See the message above.
  pause
  exit /b 1
)
