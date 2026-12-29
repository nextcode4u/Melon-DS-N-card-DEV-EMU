# N-Card in melonDS

Open **N-Card** on the menu bar or press **Ctrl+Shift+N**. The bundled Windows build needs only `melonDS.exe`. It creates settings and working files as you use it. The default workspace is **Documents/melonDS/N-Card**.

## Start with a virtual cart

1. Choose an empty workspace in **Virtual cart**. Pick a capacity and optionally add your own games, stock backup or cheats.
2. Select **Create cart and install XuluDisk**. Allow room for both the temporary filesystem and the NAND image.
3. Pick a launcher and select **Start emulation**. Close the emulation window to return to the tools. Use the arrow keys, A/B/X/Y, L/R, T for Start and S for Select.

To reopen a cart, browse to its folder. Keep `nand.bin`, `id.txt`, `changes.ncs` and any journal branches together. The journal holds changes made during emulation. Back up the whole folder with emulation closed.

## Work with backups

**Files and saves** can import a raw capture into a new subfolder. Enter the eight-digit ID shown by Check Cart. Each page needs 2,048 data bytes and 64 spare bytes, interleaved or in two matching files. Keep the original dump. Import verifies the copy but cannot prove the original filesystem is healthy.

DSi sessions use a 3 GiB virtual SD. Keep its image and companion `.idx` together. Close the guest and use **Export virtual SD dumps** or **Export EeviCart dumps** on Windows to extract completed dumps. Use **Open folder** to see the workspace.

**Diagnostics** runs USB simulations, checks overlays and creates disposable test branches. Select the intended journal before starting a session.

## Connect a physical cart

Close the EeviCart desktop app. In **EeviCart**, enter the reader port, select **Check reader** and try **Open nrioTool · Read only** first. The SRAM baseline and comparison tools let you check retention across a power cycle.

**Physical writes** is experimental and requires a service build and explicit confirmation. It can overwrite real NAND and SRAM. Back up the cart first and keep the reader connected until the session closes. Read the [service notes](SERVICE.md) before using it.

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
