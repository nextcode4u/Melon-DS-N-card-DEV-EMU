# N-Card Lab 21 for Windows x64

[Read a physical N-Card with EeviCart](EEVICART.md)

See [Lab 21](LAB21.md) for overlay preparation, verification and map timing.

See [Lab 20](LAB20.md) for virtual cartridge NAND saves, export and dual maps.

See [Lab 19](LAB19.md) for guest diagnostics and save replay.

See [Lab 18](LAB18.md) for the 2 GiB profile, measured aliases and benchmark.
See [Lab 16](LAB16.md) for Action Replay testing and the compatibility suite.

See [Lab 15](LAB15.md) for recovery and USB tests.

See [DSi homebrew](DSI.md) for Run-DSi.cmd.

See [Lab 13](LAB13.md) for FaultLab.exe and full NAND import.

In DS mode, F5 saves an in-memory checkpoint. F8 restores into a separate overlay.
After the first setup, Test-USB.cmd runs both simulated writers. See LAB12.md
for the controls, branch selection and test limits.

1. Extract the ZIP to a writable folder. Allow 550 MiB for the default or 2.2 GiB for Sunny Flash. A 2 GiB profile requires about 4.3 GiB of free space.
2. The release kit includes xmenu.dat, XuluDisk.nds and xulumenu.dsi. Keep these beside Run-NCard.cmd.
3. To create a 1 GiB cart instead, use Run-1GiB.cmd on first setup. Otherwise double-click Run-NCard.cmd. The first run builds a virtual cart (256 MiB by default), writes the XuluDisk image into the virtual overlay, verifies it through the secondary map, then starts the emulated ARM9/ARM7 boot guest. Later runs reuse the same cart. An empty file list is normal with only the menu installed.

On first setup, either script can copy a local usercheat.dat or usrcheat.dat into DSYSTEM as USRCHEAT.DAT. The first spelling takes priority. The optional block0 backup.info profile overrides the default size. Run-DSi.cmd enables virtual SD access for lab direct boot.

To add local files on the first run, use a command prompt in the extracted folder.
For example, use `Run-NCard.cmd C:\Test\DEMO.NDS`. Supply only trusted local files.
Use simple 8.3 names with letters, digits, hyphens or underscores. The initial FAT16
volume has 32 KiB clusters. Files are added to its root. For 4 Mbit saves place your own stock XMenu backup named XMENU.BAK beside
Run-NCard.cmd before the first run. This seeds a synthetic pair of save banks
and creates DSYSTEM/XMENU.BAK and DSYSTEM/SAVETYPE.SDB. Use copies of saves.
An example with a zero-byte save-type override is
`Run-NCard.cmd GAME.NDS GAME.SAV GAME.4MB`. The builder never imports a
physical cart's save-bank registry. The Linux bank migration regression is
a separate developer tool.

The controls are arrows, A/B/X/Y, L/R, S for Select, T for Start and a click
on the lower screen for touch. Close the window to end the session.
This minimal interpreter frontend has no audio output, network, camera, microphone,
physical device access or Qt settings. The emulated clock starts at its default.
Windows x64 binaries were tested under Wine on Linux. Native Windows remains untested.

To change launchers or the initial file list, close the app and rename the
entire cart directory first. Keep the old directory for rollback. Do the same
after an interrupted setup. Never point these utilities at a drive or a hardware dump.

The base nand.bin stays unchanged. Changes including SRAM reside in changes.ncs.
fat.bin is the initial filesystem, not a live view. readback.nds is retained
for comparison. Avoid using a second instance on the same image.

Advanced commands from the extracted folder

* `NCard.exe cart @installed` launches the mapped DS payload from the virtual cart.
* `NCard.exe cart xmenu.dat` starts the menu directly with the same cart.
* Set MELONDS_NCARD_TRACE=1 to inspect sampled bus traffic.

The lab direct-boots a reconstructed first stage, which then issues the
cartridge setup commands. The earliest console and ASIC power-on steps
and exact hardware timing remain unverified. InstallLab runs the host-side nrioTool allocation
loop on a synthetic layout. It does not execute the complete nrioTool installer UI.
Keep real saves and hardware separate. This is experimental software.

See tools/ncard/README.md in the accompanying source for results and limitations.
The executable sources are provided in the source archive. Run tools/ncard/windows.sh
from Linux with CMake and the MinGW-w64 x86_64 POSIX toolchain to rebuild.

## Startup options

Keep BootLab.nds in the extracted PC folder. Never flash it. For an optional
private profile, put main.bin (262144 bytes) and spare.bin (8192 bytes) in
a block0 folder beside Run-NCard.cmd before the first run. Include the
matching backup.info to reproduce the recorded NAND ID, capacity and page
count. The builder checks both file sizes and CRCs before using the metadata.
Without backup.info the two-file option uses 128 pages on the default
256 MiB virtual device. A manifest can also specify a 64-page pair of
131072 and 4096 bytes respectively. Use a matched
pair from your own backup. The files are read into a new synthetic cart.
Without that folder the new cart uses a direct primary route. Previously
created Lab 2 folders keep the old secondary launch until you rename the
cart folder and create a fresh image.

* Hold L and R while the emulator window has focus during startup to test XuluDisk recovery.
* Trace-Boot.cmd runs the existing image and replaces cart/boot-trace.log.
* Direct-XuluDisk.cmd uses the secondary table explicitly to isolate early boot problems. A successful direct launch does not mean the primary path works.

The Windows app uses a minimal software-rendered window and has been
tested under Wine. The full boot model and test limits are in the source
archive under tools/ncard/boot/README.md.

## If the previous version stopped at image.c line 27

Extract this Windows ZIP to a fresh writable folder. Copy your existing
xmenu.dat and XuluDisk.nds beside Run-NCard.cmd and run it. No compiler
is required. Leave the old cart folder where it is. An empty cart
folder is also accepted. A nonempty, incomplete cart is preserved.
Setup uses the Windows exclusive file creation API for FAT, NAND and
readback outputs and reports OS errors. If creation fails, keep the
message with the file name and error number. No physical cart is needed.

The legacy handoff compatibility model is enabled for boot tests by
default. Set MELONDS_NCARD_STRICT=1 before launching to reproduce the
older behavior. This switch disables only the Lab 4 legacy adjustments.
