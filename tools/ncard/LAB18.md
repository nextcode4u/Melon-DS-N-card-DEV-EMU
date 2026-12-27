# Lab 18 for Windows x64

Extract into a new writable directory. Keep any previous cart and its matching
emulator together. Use copies of local files. The kit contains no user cart,
game, save, firmware dump, cheat database or BIOS.

* Run-NCard.cmd creates a 256 MiB virtual cart or opens the existing one.
* Run-2GiB.cmd chooses the 128-page 2555D5EC profile. Use a fresh folder
  with at least 5 GiB free. The first build writes two large files and may
  take several minutes. A different existing cart or block0 folder is refused.
* Run-DSi.cmd launches the DSi menu with a separate virtual SD.
* To seed a new profile, pass local files on the first invocation. Use unique
  short names, for example GAME.NDS. See WINDOWS.md for bank setup and controls.
* Use the included benchmark instructions only for the matching interpreter
  and game call site. Logs contain access metadata.
* The desktop checker and SD utilities have separate entry points. Do not
  install the Windows programs on physical hardware.

## Hardware evidence

For ID 2555D5EC, MapProbe9 observed identical low reads for base 0x300000
plus 4, 32, 256, 2048, 4096, 8192 and 16384 bytes. These seven selections
now resolve to the measured baseline. Direct selections at 0x300000 and
0x320000 stay distinct. Other addresses and IDs retain the original model.
This is a sample-based rule. It cannot establish the ASIC's general decoder,
independent latency, power-loss behavior or simultaneous physical bus timing.

MakeCart supports 32 KiB cluster seeding for FAT12 and FAT16 volumes.
Recreate checkpoints after updating the emulator.

## Automated checks in the source checkout

Use the Lab 16 JSON fixture configuration. The integration group runs
driver sync, launcher verification, LIB reports, save previews, fault
injection, benchmark parser and independent FAT seed tests. Add
`library_dir` for a recursive scan of local .nds files. Optional
`library_db` and `references` select a copied SAVETYPE.SDB and the
three pinned capacity tables. Use new output directories for each run.

    python3 tools/ncard/compatibility.py local.json results --group integration --group library

The library group compiles the host checker and runs both linked ARM9
selectors. Use this additional Linux smoke test for actual guest launches
on trusted copies, with one new virtual volume per input.

    xvfb-run -a python3 tools/ncard/library-boot.py /path/to/xmenu.dat guests.csv /path/to/games/*.nds

Supply --stock /path/to/XMENU.BAK for the banked setup. The harness imports
no saves. It stages an empty same-basename .4MB marker only when the input
has one. It presses A once on the selected title, leaving any subsequent
warning or confirmation for manual review. No-handoff results require
inspection. The detector looks for the tested B7 timing word and 300 frames
of activity in the DS executable range. A handoff cannot certify gameplay
or persistence. Use --frames or --timeout to adjust the budget. The script
removes only disposable test volumes.
