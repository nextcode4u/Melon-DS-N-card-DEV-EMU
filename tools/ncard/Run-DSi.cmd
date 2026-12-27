@echo off
setlocal
cd /d "%~dp0"
set "MELONDS_NCARD_DSI=1"
set "MELONDS_NCARD_LAB_SD=1"
set "MELONDS_NCARD_USB="
set "MELONDS_NCARD_USB_TEST="
set "MELONDS_NCARD_BOOT="
set "MELONDS_NCARD_TRACE=1"
set "app=xulumenu.dsi"
if not "%~1"=="" set "app=%~f1"
if not exist "%app%" goto missing
if exist cart\ready.txt goto launch
set "NC_SETUP_ONLY=1"
call Run-NCard.cmd
if errorlevel 1 exit /b 1
:launch
NCard.exe cart "%app%" 2>cart\dsi-trace.log
if errorlevel 1 goto failed
exit /b 0
:missing
echo Place xulumenu.dsi here or drop a DSi-capable launcher on Run-DSi.cmd.
pause
exit /b 1
:failed
echo DSi startup failed. See cart\dsi-trace.log.
pause
exit /b 1
