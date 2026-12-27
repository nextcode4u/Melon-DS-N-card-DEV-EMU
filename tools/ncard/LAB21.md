# N-Card Lab 21

Read [Lab 20](LAB20.md) for save persistence and journal compatibility. The controller still uses the original C1 and B7 paths. Data overlays change the launcher's FAT-to-ROM mapping. No private image, patched game or retail save is supplied.

## Overlay verification

See docs/data-overlays.md in the kit. Build on a PC using Python 3.9 or newer. Put the sidecar next to the unedited image in the virtual cart filesystem. A file alongside nand.bin on the host is outside that filesystem. Make a backup before building or updating a virtual cart.

    python xov.py build Game.nds Edited.nds Game.XOV
    python xov.py verify Game.nds Game.XOV

After the guest exits, use the actual lower and optional upper slot from the launch trace. Example commands follow.

    MapCheck.exe cart Game.XOV 300000
    MapCheck.exe cart Game.XOV 300000 340000

MapCheck opens an existing virtual cart and replays every mapped sector of the supplied cache. It issues no program, erase or save operations. It handles the two relocated entries at the beginning of the upper bank. Exit 0 means every replacement sector matched. Exit 1 indicates mismatched data. Exit 2 indicates incomplete inputs or a setup error. Use a separate copy of each cart for negative tests.

## Cartridge measurement

MapTiming.dsi is a separate DSi homebrew diagnostic. The Windows build can run it with a prepared virtual DSi cart and the same setup as Run-DSi.cmd. For eventual hardware tests launch it directly from DSi SD with an N-Card already containing distinct maps. Never install it as a menu or firmware. It initializes Slot-1 and reads existing entries without mounting FAT or writing NAND or saves. It changes the volatile map selection. Photograph the final screen and power off. When no suitable pair is present, keep that result. Do not erase tables to create a pair.

The probe checks the chip ID twice and looks for distinct 512-byte references at the same aligned logical address. It prefers two game maps and can use a game and boot pair. It measures 64 same-map reads and 64 transitions including verification in both directions. B7 is the same-map read, C1 includes the four selection commands, B7+ is the first read after switching. The three numbers are minimum, upper median and nearest-rank p95 in timer ticks. They include host instruction overhead. Table construction, file access, DMA and asynchronous save traffic are outside the timed section. A timeout, timer wrap or comparison failure invalidates the run.

Seven out-of-range addresses are read twice. FF, zero and flat mean uniform responses, data means stable nonuniform bytes and diff means the two reads disagreed. CRC32 describes only the second read. The emulator still reports these requests as unhandled and supplies FF. This is a provisional response. No hardware calibration is inferred from emulator output.

For each screen, transcribe exactly the ID line, slot pair line, three timing rows and seven boundary rows. Omit headings and footer. Use the same cart contents, ID, maps, offset and clock settings for comparison. The report checks the ID and slot metadata. A pair of captures cannot establish a general timing profile for all boards.

    python map-report.py emulator.txt --hardware hardware.txt

The comparison reports midpoint differences in ticks and any unstable or different sectors. It never edits a profile. Keep unmatched captures separate. The optional hardware argument should only contain a physical measurement.
