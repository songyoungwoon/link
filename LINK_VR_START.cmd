@echo off
setlocal
rem Start the LINK browser Home screen in VR.
if not exist "%~dp0build\vr\Release\LINK.exe" (
  echo Build LINK VR first: powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\build-vr.ps1" -Test
  pause
  exit /b 1
)
start "" "%~dp0build\vr\Release\LINK.exe" --vr
