@echo off
setlocal
cd /d "%~dp0"
if not exist cart\ready.txt goto setup
set MELONDS_NCARD_TRACE=1
set MELONDS_NCARD_BOOT=1
if not exist cart\boot.txt goto previous
NCard.exe cart BootLab.nds 2>cart\boot-trace.log
goto done
:previous
NCard.exe cart @installed 2>cart\boot-trace.log
:done
echo Trace written to cart\boot-trace.log
exit /b
:setup
echo Run Run-NCard.cmd first to create your virtual cartridge.
pause
exit /b 1
