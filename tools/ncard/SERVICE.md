# EeviCart service build for Windows x64

**Experimental. Use a disposable DS-Linker.** The ordinary NCard.exe does not include physical write support. The separate NCard-Service.exe build uses the same emulator core with a hardware backend. Run one instance at a time from a writable folder with a trusted copy of nrioTool.nds.

The tested combination is an ECR01 reader on firmware 0.7.0 and a 2 GiB DS-Linker using NAND ID 2555D5EC and board word 10830000. Other cartridges can share these IDs. Check which cartridge is actually in the reader.

## Read the save first

Close the EeviCart desktop app. Replace COM5 with the reader port on your PC.

    NCard-Service.exe eevisave:COM5 nrioTool.nds

This reads 256 KiB of physical SRAM, compares repeated SPI samples to the cartridge save window and creates a verified copy in a fresh EeviBackup-N folder. All guest changes stay in RAM. Close the emulator before starting another session. The virtual SD persists separately.

## Test physical writes

    NCard-Service.exe eeviwrite:COM5 nrioTool.nds

The window says **PHYSICAL WRITES ON**. Guest actions that write NAND or SRAM now change the cartridge. Only run the operation you intend. Keep USB connected and wait for the final result before closing the window. A slow operation may take several minutes. Closing the emulator, a power loss or a failed transfer can interrupt a filesystem transaction or firmware update.

* Check Cart first. Preserve backups before continuing. If a game save is pending, use Guided Setup to review and finish the save. Reopen Check Cart and press Start for the FAT report.
* The service build saves and verifies each original 128-page NAND block before its first change in the session. Each block file contains 128 consecutive records of 2048 data bytes and 64 spare bytes. Filenames use the block's hexadecimal main-data address. Keep the backup folders, virtual SD and index together. These are partial recovery records, not a complete NAND dump or automatic rollback.
* The backend programs the secondary firmware area, game map window and storage starting at 0xF00000. The primary boot region and other reserved ranges are protected. Boot repair, full-device formatting and battery tests are outside the verified workflow.
* The service build ignores scripted button input. NAND operations poll all four ready lanes before checking status, with a bounded timeout. Readback is mandatory after SRAM changes, NAND page programming and block erasure. On failure stop, keep the logs and backups, and inspect the cart in read-only mode. Never retry an interrupted update blindly.
* SRAM is sampled at session start. A matching in-session display is insufficient evidence of persistence. Close the session, reopen in snapshot mode and compare the new backup. A real console is still required for native boot, game compatibility and battery retention testing.

Both modes use the 3 GiB virtual SD described in EEVICART.md. The emulator refreshes its reserved sd:/nrioTool.nds from the selected launcher for NitroFS access. Store unrelated files elsewhere.

## Developer build

Run tools/ncard/windows.sh first, then tools/ncard/build-service.sh with the same Windows build directory. Only the second command builds the service executable. Do not define the service macro globally or distribute this executable as the ordinary launcher.
