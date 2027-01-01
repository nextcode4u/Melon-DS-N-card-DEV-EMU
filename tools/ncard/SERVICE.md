# EeviCart service build for Windows x64

**Experimental. Use a backed-up test N-Card.** The ordinary NCard.exe does not include physical write support. The separate NCard-Service.exe build uses the same emulator core with a hardware backend. Run one instance at a time from a writable folder with a trusted copy of nrioTool.nds.

The tested combination is an ECR01 reader on firmware 0.7.0 and a 2 GiB DS-Linker using NAND ID 2555D5EC and board word 10830000. This is a hardware test result. Service access uses the detected NAND geometry and checks the SRAM interface independently of cartridge branding. Other cartridges can share these IDs. Check which cartridge is actually in the reader.

A service session checks an 8 KiB reader test pattern before accessing
physical saves or enabling writes. ECR01 patch versions in the 0.7 series
can use the write path. Newer protocol families can try a read-only
snapshot after identification, NAND checks and the transfer test. The
transport test alone cannot establish write compatibility.

The Explorer mount runs in a separate NAND-only mode. It does not switch save banks or access physical SRAM, firmware or launch maps for writing. See [Mount a drive](GUI.md#mount-a-drive-in-windows-explorer).

## Read the save first

Close the EeviCart desktop app. Replace COM5 with the reader port on your PC.

    NCard-Service.exe eevisave:COM5 nrioTool.nds

This reads 256 KiB of physical SRAM, compares repeated SPI samples to the cartridge save window and creates a verified copy in a fresh EeviBackup-N folder. All guest changes stay in RAM. Close the emulator before starting another session. The virtual SD persists separately.

## Test physical writes

    NCard-Service.exe eeviwrite:COM5 nrioTool.nds

The window says **PHYSICAL WRITES ON**. Guest actions that write NAND or SRAM now change the cartridge. Only run the operation you intend. Keep USB connected and wait for the final result before closing the window. A slow operation may take several minutes. Closing the emulator, a power loss or a failed transfer can interrupt a filesystem transaction or firmware update.

* Check Cart first. Preserve backups before continuing. If a game save is pending, use Guided Setup to review and finish the save. Reopen Check Cart and press Start for the FAT report.
* The service build saves and verifies each original NAND erase block before its first change in the session. Each block file contains 64 or 128 consecutive records of 2048 data bytes and 64 spare bytes. Filenames use the block's hexadecimal main-data address. Keep the backup folders, virtual SD and index together. These are partial recovery records, not a complete NAND dump or automatic rollback.
* The backend programs the secondary firmware area, game map window and the FTL area starting one MiB before data block 64. The primary boot region and other reserved ranges are protected. Boot repair, full-device formatting and battery tests are outside the verified workflow.
* The service build ignores scripted button input. NAND operations poll all four ready lanes before checking status, with a bounded timeout. Readback is mandatory after SRAM changes, NAND page programming and block erasure. On failure stop, keep the logs and backups, and inspect the cart in read-only mode. Never retry an interrupted update blindly.
* SRAM is sampled at session start. A matching in-session display is insufficient evidence of persistence. Close the session, reopen in snapshot mode and compare the new backup. A real console is still required for native boot, game compatibility and battery retention testing.

Both modes use the 3 GiB virtual SD described in EEVICART.md. The emulator refreshes its reserved sd:/nrioTool.nds from the selected launcher for NitroFS access. Store unrelated files elsewhere.

## Developer build

Run tools/ncard/windows.sh first, then tools/ncard/build-service.sh with the same Windows build directory. Only the second command builds the service executable. Do not define the service macro globally or distribute this executable as the ordinary launcher.

## Check battery retention without starting a game

1. With the same N-Card in the reader and the desktop app closed, run `NCard-Service.exe --battery COM5`. Note the new EeviBackup-N folder printed after verification. Keep it private.
2. Disconnect the reader completely. Record the time. Leave it unplugged for the interval you want to test. An overnight or longer check can catch a problem missed by a short test.
3. Reconnect the same cart without launching a game. Run `NCard-Service.exe --battery COM5 EeviBackup-1`, substituting your actual baseline folder. A verified nrioTool BATTnnn folder also works.

Both commands are read-only on the cartridge. They save a fresh physical SRAM snapshot to the PC. The comparison checks two exact 256 KiB baseline files, reports changed bytes, bits and first offset, and leaves the originals intact. Exit codes are 0 for a verified baseline or match, 1 for changes, and 2 for an inconclusive check. A uniform baseline cannot establish retention. A uniform result after a nonuniform baseline is reported as a change.

A match covers only the time tested. Neither elapsed time between files nor a reader reset proves the cartridge spent that time unpowered. The reader cannot distinguish identical cart models, infer battery voltage or rule out other causes of a changed save.
