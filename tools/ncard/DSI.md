# Lab 14 • DSi homebrew with a virtual N-Card

## Windows

Extract the Windows kit into a writable folder. Double-click **Run-DSi.cmd** to start XuluMenu. The first launch creates the default 256 MiB cartridge if needed. An empty game list is normal. To seed games during initial setup, start with Run-NCard.cmd as described in [WINDOWS.md](WINDOWS.md).

Drop a DSi-capable homebrew executable such as nrioTool.nds onto **Run-DSi.cmd** to use that app with the same cart. The executable must declare TWL support in its header. Use **Run-NCard.cmd** for the regular DS boot path. For startup errors see cart/dsi-trace.log.

## Linux

From the project root, with a built Qt frontend and an existing Lab cartridge directory, run

    tools/ncard/dsi.sh /path/to/cart /path/to/xulumenu.dsi

For a fresh automated test with the guest files supplied locally, run

    tools/ncard/dsi-test.sh NEW_FOLDER xmenu.dat XuluDisk.nds xulumenu.dsi nrioTool.nds

The test needs the Linux lab tools, Xvfb, xdotool and mtools. It checks cold persistence, the filesystem and an nrioTool report on the virtual SD.

## Storage and limits

DSi direct boot uses built-in BIOS replacements and generated firmware. No physical SD, console dump or real cartridge is required. The launcher runs separately from Slot-1. The DS and DSi paths share cartridge changes. Close one before starting the other. Back up the entire cart folder with the emulator closed.

The emulator manages dsi-lab.img and its index inside the cart folder. Keep personal disk images separate. Folder sync is off by default. On Linux the profile under profile-dsi stores an absolute SD path. Regenerate the profile if moving the cart.

Use DS mode for F5/F8 checkpoints and scripted USB tests. Restoring a checkpoint cannot roll back the independent SD image alongside the cart. This mode tests homebrew direct launch, without reproducing the full DSi system menu boot sequence.

## Native DSi startup with the replacement BIOS

N-Card sessions implement ARM9 streaming SHA-1 calls 0x24 through 0x26
with the emulator's SHA-1 library. State travels with the guest context,
including copies in DTCM. This path requires the built-in TWL ARM9 BIOS,
main-memory addresses and the default hash routine. DS compatibility mode
and external ARM9 BIOS sessions keep their own handlers.

Phineas and Ferb Ride Again (VPFV revision 0) reached language selection
and the main menu using the interpreter and generated firmware. Previously
that image stopped at 34 mapped reads. The older VPFE result is a separate
US build and needs a fresh test. This check covers startup only.
