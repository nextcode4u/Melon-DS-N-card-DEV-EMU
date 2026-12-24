@echo off
setlocal
cd /d "%~dp0"
if not exist cart\ready.txt goto missing
if not exist XuluDisk.nds goto missing
set "MELONDS_NCARD_FORK="
set "MELONDS_NCARD_USB_TEST=1"
set "MELONDS_NCARD_TRACE=1"
echo Testing the synthetic disk in RAM. No physical USB drive is mounted.
set "MELONDS_NCARD_USB=d12"
NCard.exe cart XuluDisk.nds 600 2>cart\usb-d12.log
if errorlevel 1 goto failed
echo PASS D12
set "MELONDS_NCARD_USB=d14"
NCard.exe cart XuluDisk.nds 600 2>cart\usb-d14.log
if errorlevel 1 goto failed
echo PASS D14
echo Both controllers passed. Logs are in cart.
pause
exit /b 0
:missing
echo Run Run-NCard.cmd once and keep XuluDisk.nds beside this test.
goto end
:failed
echo Test incomplete. Check the USB logs in cart.
:end
pause
exit /b 1
