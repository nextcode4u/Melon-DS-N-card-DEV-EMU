# Lab 13 compatibility and recovery

## Windows fault tests

Close the emulator before running FaultLab.exe in a command prompt inside
the extracted Windows folder. Start with an initialized virtual cart.
The utility reads the existing state and creates a numbered branch. It
does not replace the original save, change the base NAND image or access
physical hardware. Keep any private data and test results local.

| Command | Simulated condition |
| --- | --- |
| `FaultLab.exe cart dead` | Entire 256 KiB SRAM window loses its contents and reads as FF |
| `FaultLab.exe cart decay 64 12345` | Flip exactly 64 distinct bits in SRAM with seed 12345 |
| `FaultLab.exe cart data 0x887 1 77` | Flip one bit in physical page 0x887, without updating ECC |
| `FaultLab.exe cart spare 0x887 3 77` | Flip three bits in the spare area of that page |

Page numbers are zero-based physical rows, each with 2048 data bytes
and 64 spare bytes. A seed is repeatable for the same input. Faults
simulate a single event, not a measured discharge curve or permanent
bad cell. Use the printed fork number. For example, to boot fork 2

```bat
set MELONDS_NCARD_FORK=2
Run-NCard.cmd
set MELONDS_NCARD_FORK=
```

Run FaultLab against the original changes.ncs each time. It does not
automatically select a prior branch. It uses the same size and erase-history
limits as checkpoints. If creation fails, discard only the incomplete
new branch after identifying it. Keep the original overlay and NAND.

## Full NAND capture import

Python 3.10 or newer is needed on the host. Use trusted local captures.
The import needs room for a complete copy. These examples use paths
relative to the lab tools (or the extracted Windows kit).

```sh
python import-cart.py interleaved.bin cart --info block0/backup.info
python import-cart.py nrio-full.bin cart --spare full-spare.bin --id 2555D5EC
```

Choose **one** form and a new output directory. The interleaved format
contains 2112 bytes per page. A split capture needs 2048-byte data pages
plus matching 64-byte spare records for **every** page in the same order.
A block-0 spare file cannot supply the rest of a main-only cart dump.
Neither capacity nor a filename reliably identifies the NAND chip.
Use --info to check the recorded ID, page count and first-block CRCs,
or --id with the known chip ID when no manifest is available. The
import receipt contains the SHA-256 of the interleaved copy. A matching
receipt verifies a copy, not the original dump's hardware correctness.

The imported cart boots from its existing layout. The importer adds no
firmware, menu, battery state, or missing metadata. Use Run-NCard.cmd
with a fresh kit and the output named cart, or run
`tools/ncard/run.sh /path/to/cart @power` on Linux. First boot may change
the disposable overlay. Keep original files separate. Do not restore
lab outputs to a physical cartridge.

## Linux release checks

Run from the source root. Follow README.md for dependencies and build
the emulator and boot guest first. Use a local archive directory with
only the relevant ZIP files. Allow several GiB of temporary space.

```sh
tools/ncard/qualify.sh profiles xmenu.dat XuluDisk.nds new-results
```

Each group must pass. Results and screenshots can contain private data.
The command stops on a failed group. A missing or invalid archive fails
the archive group. No host program can infer full hardware equivalence
from passing this suite.

* **Faults** compare complete raw and split imports and check that SRAM,
  data and spare faults affect only the requested area of each branch.
* **Interruptions** start with a known earlier synthetic payload. They
  interrupt each erase and page program of a six-allocation install,
  model either no change or a half-completed operation, then restart
  the installer. The full first 640 pages including spare bytes must
  match an uninterrupted reference. This measures reinstallation on
  synthetic NAND. It does not test an unattended boot halfway through
  installation, an actual hardware power cut or the entire installer UI.
* **Storage** tests both erase geometries, remapping, fault retries,
  boot, persistence and FAT consistency.
* **Session** tests Qt checkpoints, branch isolation and two simulated
  Slot-2 writers with a scripted host.
* **Boots** are described in [the replay guide](boot/README.md).

A separate save regression requires private known-good material. Supply
a generator-created cart, a matching pending overlay, the direct XuluDisk
launcher, the FAT save path and independent old and expected save files.
The two expected contents must differ.

```sh
tools/ncard/save-replay.sh cart pending.ncs XuluDisk.nds \
  ::Games/DEMO.SAV old.sav expected.sav new-save-results
```

This replays the original, erased SRAM and 64-bit decay branches. Use
a title with integrity checks and a pending record known to be recoverable
in the original run. The damaged runs must retain the old disk save
and pending journal. The healthy run must publish the expected save
and clear the journal. Do not use the synthetic FAT exporter on hardware
dumps. For the standalone Linux fault utility build with

```sh
g++ -std=c++17 -O2 tools/ncard/scenario.cpp src/NCard.cpp -o FaultLab
```
