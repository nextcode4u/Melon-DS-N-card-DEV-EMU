# EeviCart with the N-Card lab

Use **Check Cart** or the **file browser** in nrioTool to inspect a real N-Card.
The reader supplies NAND pages on demand, including the 64 spare bytes per page.
The emulator handles Slot-1 commands and timing locally.

## Windows x64

1. Extract the kit to a writable folder. Close the EeviCart desktop app and insert the N-Card.
2. Run **Run-EeviCart.cmd** and enter the reader port from Device Manager, such as COM5.
3. Use arrows and A/B to navigate. T is Start, S is Select. Click the lower screen for touch.
4. Close the window before swapping cartridges. After a disconnect, reconnect and start a fresh session.

For a quick check without the emulator, run `EeviProbe.exe COM5`.
To launch directly, run `NCard.exe eevicart:COM5 nrioTool.nds`.
For an automated boot with no window or input, append a frame count such as `700`.
Build with `bash tools/ncard/windows.sh` and place your DSi-capable nrioTool.nds alongside NCard.exe.

## Getting a dump onto Windows

1. In **Dump Cart Data**, choose **Quick NAND sample** or **Full NAND dump to DSi SD**. Both save main data only. Wait for completion, then close the emulator.
2. Run **Export-Dumps.cmd** beside NCard.exe. No reader is needed for export.
3. Open the numbered export folder under **EeviCart-Lab**. The quick sample is `nrio_data.bin`, the full dump is `nrio-full.bin`, the logical FAT backup is `nrio_fatimage_dump.bin`, and the map is `udisk-map.bin`. Numbered copies are included. Unfinished `.part` files stay on the virtual SD.

Every export copies all matching dumps to fresh folders. Allow room for both the virtual SD and the exported files. Keep dumps private.

The Windows reader now uses a separate 3 GiB FAT32 image, `EeviCart-Lab/dsi-dumps.img`. It grows on disk as needed. The older `dsi-lab.img` stays untouched. To retrieve old dumps, put the new kit alongside the original EeviCart-Lab folder and run the exporter. It reads both images without writing to them.

The `.idx` SIZE field is in bytes. Keep the image and index together. Editing SIZE is unsafe because a size mismatch can trigger reformatting. To start fresh, close the emulator and move both files to a backup folder.

The Windows launcher refreshes the reserved `sd:/nrioTool.nds` in the virtual SD image when you launch nrioTool.nds. This lets the guest find bundled menu and recovery assets.

## What persists in the ordinary build

* The reader resets the slot and checks the DSGB header, NAND ID and addressing. It sends only fixed identification and read sequences. Guest commands never go to USB.
* Virtual NAND changes disappear on exit. Physical SRAM is never read or written. Simulated SRAM starts empty, so pending saves and battery checks do not reflect the actual cartridge. Do not use this session to recover SRAM, verify physical repairs or test physical save retention.
* The Windows virtual SD persists in the working directory. Files copied to it can contain private data. Use separate folders for separate test runs.
* Persistent cartridge journals and checkpoints are unavailable in reader mode. USB round-trip time affects wall-clock speed. Emulator timing results do not measure cartridge latency.

## Linux

With a locally accessible serial port and an existing lab DSi profile, run from the repository root

    env -u MELONDS_NCARD_STATE -u MELONDS_NCARD_ID MELONDS_NCARD=eevicart:/dev/ttyACM0 MELONDS_NCARD_DSI=1 MELONDS_NCARD_LAB_SD=1 ./build/melonDS /path/to/nrioTool.nds

Check the console for a successful attachment. Close the session on any reader error.
The standalone probe builds with `g++ -std=c++17 -O2 tools/ncard/eevi-probe.cpp -o EeviProbe`.
Run `bash tools/ncard/test.sh` for the virtual cartridge and simulated serial tests.

Tested on ECR01 firmware 0.7.0 with a 2 GiB N-Card. Other models and firmware versions need verification.
See the [EeviCart serial protocol](https://github.com/Eevitronics/eevicart-serial-api/blob/main/PROTOCOL.md).

## Separate developer write test

**Use only on a disposable DS-Linker.** This experiment physically programs one page and erases its entire 128-page block. Disconnects or errors can leave a programmed page behind. Each run consumes an erase cycle. Never swap cartridges during the test.

Build the separate harness from the repository root with assertions enabled.

    g++ -O2 -std=c++17 -DNCARD_EEVI_SCRATCH tools/ncard/eevi-scratch.cpp src/NCard.cpp -o eevi-scratch

Run `eevi-scratch COM5` to inspect the four game-map blocks without writing. Substitute your actual port. Only if the intended block was reported erased, use `eevi-scratch COM5 --test-erased-block=380000` with the exact six-digit address from your own scan. A matching NAND ID alone cannot identify a particular cartridge.

The harness requires ID 2555D5EC and reads the entire map window twice, including spare bytes. It rejects any occupied byte in the selected block. It drives the emulator's page program and erase paths with a fixed pattern, checks physical readback before erase, and compares the complete window after erase. Stop on any mismatch. Reopen in inspection mode to check the block after a slot reset.

Verified on ECR01 firmware 0.7.0 with a 2 GiB DS-Linker. The normal Windows kit and Qt emulator exclude this write path. General guest writes, firmware updates and physical SRAM access remain outside this test.

## Read-only B7 map comparison

Run `EeviProbe.exe COM5 --check-map` with the reader app closed. This optional check selects map bases temporarily, compares B7 responses with raw NAND sectors and resets the slot. It skips uniform sectors. An in-range pass requires zero and populated entries. The 2 GiB test also checks erased entries. Smaller chips skip out-of-range references and report the narrower coverage. An inconclusive check on a different layout does not imply corruption.

The ECR01 0.7.0 reader at speed 4 returned the sector at byte offset 790 of the sampled transfer. On the 2 GiB DS-Linker with NAND ID 2555D5EC and setup word 10830000, seven bases and thirteen offsets produced 375 matching nonuniform reads (five repeats per case). This includes lookups past the 256 MiB boundary that reached a known table from two earlier bases. The emulated address is formed by reading the 32-bit little-endian word at `map + (offset >> 14) * 4`, retaining bits 30 through 14 and taking bits 13 through 0 from the requested offset. An erased entry selects the final NAND chunk. A zero entry selects the first.

Automatic selection uses this model for 2555D5EC. For virtual carts, set `MELONDS_NCARD_MODEL` to `auto`, `generic`, `linker` or `sunny` to compare controller behavior without changing the NAND image. Launcher validation still rejects unsafe mappings. The USB framing offset is not a measurement of native DS switching latency.
