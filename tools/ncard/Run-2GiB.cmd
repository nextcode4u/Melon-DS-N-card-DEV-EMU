@echo off
setlocal
cd /d "%~dp0"
if exist cart\ready.txt (
  findstr /i /x /c:"0x2555d5ec" cart\id.txt >nul
  if errorlevel 1 goto mismatch
) else (
  if exist block0 goto mismatch
)
set "NC_LAB_2G=1"
Run-NCard.cmd %*
:mismatch
echo Use a fresh extracted folder without block0 for the 2555D5EC profile.
echo Your existing virtual cart has been left alone.
exit /b 1
