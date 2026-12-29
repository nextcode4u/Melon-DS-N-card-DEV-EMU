@echo off
setlocal
cd /d "%~dp0"
echo Close the EeviCart app and insert your N-Card.
echo Physical cartridge read-only. SRAM simulated. Close before swapping carts.
set "reader="
set "portInput="
set /p "portInput=EeviCart port (e.g. COM5): "
for /f "delims=" %%P in ('powershell.exe -NoProfile -Command "$p=$env:portInput; if ($p -match '^COM[0-9]{1,5}$') { $p.ToUpper() }"') do set "reader=%%P"
if not defined reader goto failed
NCard.exe eevicart:%reader% nrioTool.nds
if errorlevel 1 goto failed
exit /b 0
:failed
echo Check your COM port, reader, cartridge and nrioTool.nds. See EEVICART.md.
pause
exit /b 1
