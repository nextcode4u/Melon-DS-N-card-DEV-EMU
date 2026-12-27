# Lab 19 for Windows x64

Extract the complete ZIP into a new writable directory. Keep old virtual
carts and checkpoints with their original build. See WINDOWS.md for first
boot, controls, 4 Mbit resources and adding your own trusted games.
No game, stock menu backup, personal database, save, BIOS or virtual cart
is supplied. The included nrioTool build is also available in the SD kit.

## Guest diagnostics

Enable both variables before launching the emulator. In Command Prompt
after creating a DS virtual cart, for example, run

    set MELONDS_NCARD_ACTIVITY=1
    set MELONDS_NCARD_TRACE=1
    NCard.exe cart xmenu.dat 2>session.log
    python diagnose.py session.log >summary.json

Use fresh output filenames. Logs can include local paths. The summary
reports sampled ARM9/ARM7 program counters, active map, card traffic,
writes and the first sampled failure of each type. Mapped reads outside
the current B7 window are counted separately. The model still returns
erased bytes for those unmapped reads. Physical behavior is unmeasured.
Unexpected commands are logged for the first sixteen events and then at
powers of two. Use the activity counter for totals.

A quiet prompt, sleeping CPU or loading screen can look like a stall.
The two Advance Wars samples showed a moving intro while the ARM9
repeatedly sampled at FFFF0238. This pattern triggers a BIOS wait
advisory. Check the screen before treating it as a failure.
A handoff means the DS timing marker and an executable address were seen
over a minimum interval. Native DSi launches use a different path. Use
screen captures and writeback checks before claiming a game works.

## Linux source tools

Use the source checkout for the following tests. The library runner
accepts directories or individual files and tests them on disposable
carts. Use trusted local backups and an isolated display.

    xvfb-run -a python3 tools/ncard/library-boot.py xmenu.dat new.csv /path/to/fixtures --start 1 --count 10 --frames 15000 --observe 1200

The results retain input positions. Use --start and a new CSV to run
a later batch. The launcher can pause on warnings. The runner does not
approve them. It imports no saves. Use --stock with your own XMENU.BAK
for virtual banks. See LAB18.md for the separate compiled selector audit.

The story fixture requires a disposable warm-cached VDEE revision-zero
DS cart, selected in Games, with an initialized blank VDEE.SAV and
no active codes. Supply a copied initial changes.ncs in the cart directory.
Keep the output private because it contains virtual media and screenshots.

    bash tools/ncard/story-replay.sh /path/to/cart xmenu.dat new-private-directory

It replays character creation, the introductory battle and the manual
save in town. It uses new processes to write back the journal and
attempt Continue. Inspect the file select and location captures for
the player name and location. The optional fourth argument is a copied
post-save overlay for repeating only the writeback and Continue stages.
A change to the save file alone is insufficient evidence of progress.
