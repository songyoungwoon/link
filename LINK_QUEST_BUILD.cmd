@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\build-quest.ps1" %*
if errorlevel 1 (
  echo.
  echo LINK Quest build failed. See the message above.
  pause
  exit /b 1
)
