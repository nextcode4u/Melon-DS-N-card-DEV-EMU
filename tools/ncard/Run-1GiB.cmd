@echo off
setlocal
cd /d "%~dp0"
if exist cart\ready.txt goto existing
if not exist cart goto inputs
for /f "delims=" %%F in ('dir /a /b cart 2^>nul') do goto partial
:inputs
if not exist xmenu.dat goto missing
if not exist XuluDisk.nds goto missing
if not exist BootLab.nds goto missing
set "NC_MAIN="
set "NC_SPARE="
set "NC_BLOCK0="
set "NC_BANK_WINDOW="
set "NC_CHEATS="
if exist usrcheat.dat set "NC_CHEATS=usrcheat.dat"
if exist usercheat.dat set "NC_CHEATS=usercheat.dat"
set "NC_BANKS="
if exist XMENU.BAK set "NC_BANKS=XMENU.BAK"
set "NC_REMAP="
set "NC_MIB=1024"
set "NC_PAGES=128"
set "NC_ID=0x2514d3ec"
if not exist block0 goto generate
if not exist block0\main.bin goto needpair
if not exist block0\spare.bin goto needpair
set "NC_MAIN=block0\main.bin"
set "NC_SPARE=block0\spare.bin"
echo Using the block0 backup with a synthetic filesystem.
:generate
if not exist cart mkdir cart
if not exist cart goto noaccess
if not exist block0\backup.info goto build
MakeCart.exe geometry block0\backup.info block0\main.bin block0\spare.bin >cart\geometry.txt
if errorlevel 1 goto fail
for /f "tokens=1,2,3" %%A in (cart\geometry.txt) do (
    set "NC_MIB=%%A"
    set "NC_PAGES=%%B"
    set "NC_ID=%%C"
)
:build
echo Building a virtual %NC_MIB% MiB N-Card, ID %NC_ID%...
MakeCart.exe %NC_MIB% %NC_PAGES% 32 fat cart\fat.bin xmenu.dat %*
if errorlevel 1 goto fail
MakeCart.exe %NC_MIB% %NC_PAGES% 32 cart\fat.bin cart\nand.bin
if errorlevel 1 goto fail
>cart\id.txt echo %NC_ID%
InstallLab.exe cart\nand.bin %NC_ID% cart\changes.ncs XuluDisk.nds cart\readback.nds
if errorlevel 1 goto fail
echo Cold>cart\boot.txt
echo Complete>cart\ready.txt
:launch
if "%NC_SETUP_ONLY%"=="1" exit /b 0
if not exist cart\boot.txt goto previous
set MELONDS_NCARD_BOOT=1
NCard.exe cart BootLab.nds
if errorlevel 1 goto fail
exit /b 0
:existing
echo Existing cart kept. Use Run-NCard.cmd or extract a fresh copy for 1 GiB setup.
pause
exit /b 1
:previous
NCard.exe cart @installed
if errorlevel 1 goto fail
exit /b 0
:needpair
echo The optional block0 folder needs main.bin and spare.bin from the same backup.
goto fail
:missing
echo Place BootLab.nds, xmenu.dat and XuluDisk.nds beside Run-NCard.cmd.
goto fail
:noaccess
echo Cannot create cart. Extract the ZIP to a writable folder and check free space.
goto fail
:partial
echo Existing incomplete cart. Rename the cart folder before trying again.
:fail
echo Startup failed. Keep the current cart folder for diagnosis.
pause
exit /b 1
