# N-Card Lab 15

## Start on Windows

Extract the full Windows kit into a new writable directory. Double-click Run-NCard.cmd for DS boot or Run-DSi.cmd for DSi homebrew. Both share one virtual cartridge. Close one before starting the other. Keep existing lab directories separate. No physical cart or SD is needed. See [Windows setup](WINDOWS.md) and [DSi boot](DSI.md).

## Flash faults

Only use disposable virtual carts. The emulator reads the base NAND without modifying it, but guest writes can change the overlay and virtual SD. For a reproducible run, copy the entire closed lab folder before starting. Run these examples separately in a fresh Command Prompt in the test copy.

| Variable | Effect |
| --- | --- |
| MELONDS_NCARD_BAD_BLOCK=18 | Every program and erase in physical block 18 fails. Existing bytes remain readable. |
| MELONDS_NCARD_WEAK_PAGE=2367 | A page program silently misses the first requested data bit transition from 1 to 0. The submitted ECC remains intact. |

Use zero-based decimal numbers. Page 2367 is in block 18 on a 128-page device. The addresses differ on a 64-page device. The examples model a failed replacement in a synthetic Sunny Flash layout. They do not identify the failing cell on a real cart.

For example, after setting up your disposable test cart, run

    set MELONDS_NCARD_WEAK_PAGE=2367
    Run-DSi.cmd
    set MELONDS_NCARD_WEAK_PAGE=

Settings persist across controller resets and follow the active device into checkpoint branches. Clear the variable for subsequent launches. Already recorded errors remain in the overlay. Use a clean copy for the healthy control.

## Linux checks

Build the Qt emulator and BootLab as described in the [lab guide](README.md). Run from the source root. Keep the executable unchanged while tests run. Use a new destination for each run.

    tools/ncard/qualify.sh PROFILE_ZIPS xmenu.dat XuluDisk.nds NEW_RESULTS xulumenu.dsi nrioTool.nds

Append three arguments for migration tests, in order. Supply a matching nrioTool source tree, a prepared bank cart and its 512 KiB test save with unequal halves. See the [bank setup guide](banks/README.md). The script reports omitted groups. The original four-argument form still runs DS checks.

- The archive comparison joins by profile name and verifies source type, chip ID, capacity, erase geometry and primary address. It checks DS cold boot at 32 KiB and direct DSi homebrew at 64 KiB. Each uses a synthetic filesystem. The captured boot maps are exercised by DS cold boot. DSi direct boot bypasses them.
- The formatter runs through bus commands on disposable images. It checks bad-block exclusion, boot parameters and both FAT copies after reset. Interruptions simulate an offline device after one completed operation in each selected stage. Recovery is a fresh format and does not preserve old files.
- Firmware tests interrupt each confirm at 0%, 1%, 50% and 99% completion, then reinstall and compare the firmware area with a clean reference. This models a range of torn writes, without claiming a physical failure distribution.
- Bank trials separately test a bad spare, silent bit failure, last program failure, second erase failure and wear exhaustion. Each must leave the registration, original banks and backup intact. The healthy run must recover both halves exactly.
- Test-USB.cmd runs the D12 and D14 guest drivers against a scripted host. After the single-sector test, synthetic volumes with at least nine reserved sectors also transfer eight sectors starting at LBA 1 and compare the result. All USB test writes stay in RAM. No host volume is mounted.

For a separate pending-save replay use local, matched fixtures. The command expects a synthetic cart with nand.bin and id.txt, a pending overlay, a path inside the virtual FAT volume and two known, different save files.

    tools/ncard/save-replay.sh --dsi CART PENDING.ncs xulumenu.dsi ::Games/NAME.SAV OLD.SAV EXPECTED.SAV NEW_RESULTS

The archive pass rate measures browser startup on these inputs only. Full DSi system boot, individual retail game compatibility, USB passthrough, analog wear and electrical timing need independent validation.
