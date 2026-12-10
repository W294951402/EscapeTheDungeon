@echo off
rem Double-click to build Packaged\EscapeTheDungeon-Windows.zip (see Package-Windows.ps1).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Package-Windows.ps1" %*
set "RESULT=%ERRORLEVEL%"
echo.
pause
exit /b %RESULT%
