@echo off
setlocal
cd /d "%~dp0"
NCard.exe --export-dumps
set "result=%errorlevel%"
pause
exit /b %result%
