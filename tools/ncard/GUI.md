# N-Card in melonDS

Open **N-Card** on the menu bar or press **Ctrl+Shift+N**. The bundled Windows build needs only `melonDS.exe`. It creates settings and working files as you use it. The default workspace is **Documents/melonDS/N-Card**.

## Start with a virtual cart

1. Choose an empty workspace in **Virtual cart**. Pick a capacity and a filesystem/cluster size. The recommended 64 KiB default uses FAT12 up to 256 MiB and FAT16 above. On 2 GiB, select FAT32 16 KiB to test the smaller cluster size. Optionally add your own games, stock backup or cheats.
2. Select **Create cart and install XuluDisk**. Allow room for both the temporary filesystem and the NAND image.
3. Pick a launcher and select **Start emulation**. Close the emulation window to return to the tools. Lab sessions inherit the active melonDS keyboard, hotkeys and controller mappings. With no controls configured, use the arrow keys, A/B/X/Y, L/R, T for Start and S for Select.

**Controller model** defaults to automatic. Choose Generic for strict
mapping, DS-Linker for measured map aliases and timing, or Sunny Flash for
estimated timing. The virtual cart retains its actual NAND ID and geometry.
Match the controller selection when restoring a checkpoint.

When external DSi BIOS files are enabled in melonDS, lab sessions copy
both DSi BIOS files and firmware to a temporary folder. They use direct
boot without the console NAND. The temporary files are removed on normal
exit. If a game stops during native startup with the built-in BIOS,
try configured DSi system files or select DS mode in XuluMenu.

To reopen a cart, browse to its folder. Keep `nand.bin`, `id.txt`, `changes.ncs` and any journal branches together. The journal holds changes made during emulation. Back up the whole folder with emulation closed.

## Import an N-Card

In **Virtual cart**, choose the EeviCart serial port and **Import from EeviCart
(read only)**. Enter a new subfolder name. Keep the reader connected until
the copy verifies. The app reads the NAND ID, copies 2,048 data bytes and
64 spare bytes per page, and checks the saved image before opening the new
virtual cart. SRAM requires a separate backup. Allow 2,112 MiB for a 2 GiB cart.

A main-only `nrio-full.bin` and a block-0 `spare.bin` cannot recreate the
whole cartridge. For example, the 2 GiB model needs 64 MiB of spare bytes.
Use a matching full capture or read the original cart with EeviCart.

## Work with backups

**Files and saves** can import a raw capture into a new subfolder. Enter the eight-digit ID shown by Check Cart. Each page needs 2,048 data bytes and 64 spare bytes, interleaved or in two matching files. Keep the original dump. Import verifies the copy but cannot prove the original filesystem is healthy.

DSi sessions use a 3 GiB virtual SD. Launching the bundled nrioTool refreshes its copy on that virtual SD. The lab adds `nrioFiles/XuluDisk.nds` only if absent, so an existing firmware file takes precedence. Keep its image and companion `.idx` together. Close the guest and use **Export virtual SD dumps** or **Export EeviCart dumps** on Windows to extract completed dumps. Use **Open folder** to see the workspace.

**Diagnostics** runs USB simulations, checks overlays and creates disposable test branches. Select the intended journal before starting a session.

## Connect a physical cart

Close the EeviCart desktop app. **EeviCart** and **Mount drive** share a serial port dropdown. melonDS checks USB product names every two seconds while either page is open and idle. A single EeviCart is selected automatically. If several are connected, choose the right one from the list. You can also type a port or use **Refresh** to return to automatic selection. Discovery sends no serial commands.

In **EeviCart**, select **Check reader** and try **Open nrioTool · Read only** first. The SRAM baseline and comparison tools let you check retention across a power cycle.

**Physical writes** is experimental and requires a service build and explicit confirmation. It can overwrite real NAND and SRAM. Back up the cart first and keep the reader connected until the session closes. Read the [service notes](SERVICE.md) before using it.

## Mount a drive in Windows Explorer

Use **N-Card → Mount drive** on Windows x64 with [WinFsp 2.1](https://github.com/winfsp/winfsp/releases/tag/v2.1) installed in its default location. Only the Explorer feature needs the system driver.

1. Choose an unused drive letter. For EeviCart, close its desktop app and check the selected COM port. For a virtual cart, first choose the workspace and journal under **Virtual cart**.
2. Leave **Read and write** unchecked for browsing and backups. To change files, check it and select **Mount physical N-Card** or **Mount selected journal**. Physical writes require separate confirmation each time.
3. Select **Open drive** to copy files in Explorer. Close files when done, select **Eject drive** in melonDS and wait for **Done** before unplugging the reader or swapping carts.

The drive shows files from the mapped FAT volume. Formatting, Windows disk repair, raw NAND and SRAM access are outside this interface. Decline Windows format or repair offers. Use the nrioTool browser for old layouts without a compatible map.

**Physical writing is experimental.** The service build accepts ECR01 firmware 0.7.x after the transfer check. Physical testing used 0.7.0. The reader checks the NAND ID and geometry and the NRIO driver validates the map. No cartridge brand or fixed storage capacity is required. Explorer uses the mapped data area only. It backs up each changed erase block in a new EeviBackup folder and verifies physical changes. It leaves the cartridge's SRAM alone. Use the separate snapshot command to back up SRAM.

Before enabling writes, the drive compares live FAT entries. Unused table padding is ignored. If copies conflict, the log shows the first affected entry and sectors and the drive opens read-only for backup. A failed FAT read triggers a fresh read-only mount attempt. Run Check Cart in nrioTool before making further changes. No repair is performed on mount.

Back up first. Applications other than Explorer can also change the drive. Allow space for backups on the PC. Writes can take considerably longer than reads.

## Release inputs

N-Card Lab 1.0.0 uses these upstream releases and their corresponding sources.

* [XuluMenu 1.6](https://github.com/ApacheThunder/XuluMenu/releases/tag/1.6) — use `xmenu.dat` and `xulumenu.dsi` from `xulumenu.zip`.
* [nrioTool 2.3](https://github.com/ApacheThunder/nrioTool/releases/tag/2.3) — use `nrioTool.nds` and `nrioFiles/XuluDisk.nds` from `nrioTool.zip`. Put the four binaries together in the payload directory.
* Run `tools/ncard/boot/build.sh` with devkitARM and ndstool to build `BootLab.nds`. Copy it from `tools/ncard/boot` to the same directory. This guest is only for virtual carts.
* Use the [nrioTool source tree](https://github.com/ApacheThunder/nrioTool/tree/037d48e47180b343fbab6c6ecc50c400bdc8bdb9) for the FAT scanner and NRIO driver. See the [XuluMenu source tree](https://github.com/ApacheThunder/XuluMenu/tree/a7235f070cb39839a9c5479c441695b770c50540) for launcher and firmware sources.

## Build and test

The Qt frontend enables `NCARD_LAB` by default. For a bundled build, add these options to the normal CMake configuration.

- Set `NCARD_PAYLOAD_DIR` to an absolute directory containing `nrioTool.nds`, `BootLab.nds`, `XuluDisk.nds`, `xmenu.dat` and `xulumenu.dsi`. Without it, the frontend looks in the workspace and beside the executable.
- Set `NRIO_SOURCE` to the absolute path of the nrioTool checkout to include the FAT rebuilder. This requires zlib.
- Set `NCARD_LAB_SERVICE=ON` for experimental hardware service features. The default is off.

Build the `melonDS` target. Single-file Windows packaging requires static Qt, SDL and other dependencies. The bundled development build uses MinGW-w64. Run the Linux worker smoke test with Python 3.8+, dosfstools and mtools.

```sh
tools/ncard/gui-test.sh build/melonDS /path/to/payload
```

The test uses a disposable workspace and never connects to a physical reader. Batch compatibility and replay tests remain available in the [developer tools](README.md).


### Explorer build

For a MinGW-w64 x64 build, set `NRIO_SOURCE` to the nrioTool checkout and `WINFSP_FUSE_INCLUDE` to the absolute path of `inc/fuse` in the WinFsp v2.1 source tree. CMake uses the NRIO mapping, ECC and replacement block sources directly. Windows loads the installed WinFsp DLL only in the drive worker. The service build flag controls whether physical writing is available.

Run the following from PowerShell with drive R free. It creates a temporary virtual cartridge, exercises Explorer filesystem operations, checks read-only reopening and simulates a failed NAND program. No physical reader is used. Add `-ProfileId 2514d3ec` for the 1 GiB SunnyFlash geometry. Use `-Mirror padding` or `-Mirror conflict` to test the FAT comparison.

```powershell
.\tools\ncard\drive\test.ps1 -Exe .\melonDS.exe -Payload C:\path\to\payload
```
