@echo off
setlocal
title ETS2 Reverse Posture Assistant - Install-Update
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -File "%~dp0installer\Setup.ps1" -Action Install
set "result=%errorlevel%"
if not "%result%"=="0" echo See README.md for manual steps. Exit code %result%.
echo.
pause
exit /b %result%
