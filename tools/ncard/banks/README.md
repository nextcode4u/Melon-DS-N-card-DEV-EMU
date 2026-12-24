# Replaying a single bad Bank 2 sector

This Linux development test requires a matching nrioTool checkout with
tests/bank-setup.c, the bank replacement implementation and the XuluMenu
sources. The emulator archive does not bundle that project or any saves.
Install the normal Linux fixture dependencies plus zlib development headers.
Use new directories. Run from the emulator source root with trusted local files.

The check accepts a 512 KiB test save whose two halves differ. It operates on
copies of the virtual device journal. It neither connects to hardware nor
changes the original NAND image, journal, backup or save.

```sh
export NC_MAIN="$PWD/block0/main.bin" NC_SPARE="$PWD/block0/spare.bin"
export NC_INFO="$PWD/block0/backup.info" NC_BANKS="$PWD/XMENU.BAK"
export MIB=1024 PAGES=128 CLUSTER=32
PREPARE_ONLY=1 tools/ncard/power.sh clean xmenu.dat XuluDisk.nds GAME.nds GAME.SAV GAME.4MB
tools/ncard/banks/check.sh /path/to/nrioTool clean GAME.SAV recovery
tools/ncard/banks/reimport.sh clean recovery repaired XuluDisk.nds
tools/ncard/run.sh repaired @power
```

The example uses the Sunny Flash geometry. MIB and PAGES for reimport must
match the source image. For other carts omit NC_INFO if unavailable. For a
synthetic direct route omit all three NC_MAIN, NC_SPARE and NC_INFO settings.
A .4MB override is optional for games that already use banked saving.

The initial seed writes a known test pair with ECC, flipping one data bit in
one sector of the second bank after computing the check bytes. The migration
runs nrioTool's host recovery planner, backup, spare qualification, migration
and verification routines with NAND callbacks routed through melonDS. Files
are staged in temporary cart and SD directory trees. Only the target spare is
writable during migration. The check reopens the overlay and compares all
512 KiB, the original two raw banks, the other five slots and the raw backup.
Reimport creates a fresh synthetic filesystem from the original FAT staging
image with the migrated registration and eight raw bank records. It exercises
the subsequent boot independently from the host file operations.

Do not put a generated bank registry or test window on a physical cart.
The injected error reproduces the reported symptom. It does not establish
the precise bit error, page location or failure mechanism on a physical device.
