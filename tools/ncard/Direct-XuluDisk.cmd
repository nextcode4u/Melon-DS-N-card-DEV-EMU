@echo off
setlocal
cd /d "%~dp0"
if not exist cart\ready.txt goto setup
echo Starting the installed secondary firmware directly for comparison.
NCard.exe cart @installed
if errorlevel 1 pause
exit /b
:setup
echo Run Run-NCard.cmd first to create your virtual cartridge.
pause
exit /b 1
