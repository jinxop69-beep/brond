@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0ViceAudio-Setup.ps1" -Accion Restaurar %*
pause
