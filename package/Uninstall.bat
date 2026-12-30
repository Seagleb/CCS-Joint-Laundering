@echo off
title Cash Cleaner Co-op
if not exist "%~dp0install.ps1" goto zip
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Remove %*
goto end
:zip
echo Extract the whole zip file first, then start this from the extracted folder.
:end
echo.
pause
