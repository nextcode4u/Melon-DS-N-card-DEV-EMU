# N-Card development kit for melonDS 1.1

**Lab 21** adds [overlay replay and a read-only calibration probe](LAB21.md).

**Lab 20** adds [virtual retail NAND and trace review](LAB20.md).

**Lab 19** adds [guest diagnostics and automated story replay](LAB19.md).

**Lab 18** adds [hardware alias samples, switch timing and FAT12 seeding](LAB18.md).

**Lab 16** adds [frame-based input replay, save-bank setup and automated compatibility checks](LAB16.md).

**Lab 15** adds [flash fault injection, interrupted formatting and dual-mode archive checks](LAB15.md).

**Lab 14** adds [DSi homebrew direct boot with a virtual SD and N-Card](DSI.md).

**Lab 13** adds [capture import, battery and flash faults, and release checks](LAB13.md). Lab 12 added [checkpoint, wear and USB tests](LAB12.md) alongside [timing and FAT checks](TIMING.md) and includes [bank recovery testing](banks/README.md) and [guest boot and archive replay](boot/README.md). Start there for the new power-on path. The original direct-launch tools remain available.

Lab 12 began on melonDS b86390e and was ported to the per-CPU cartridge interfaces in upstream 068ef390. Recreate checkpoints after changing emulator versions.
The guest runs its own menu, DLDI, FAT code and save writeback. The emulator supplies
cartridge responses after direct boot. No SD or physical cart is involved.

## Start here

Run from the repository root. Follow [BUILD.md](../../BUILD.md) for dependencies.
For a Linux interpreter build with the Qt frontend run

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_JIT=OFF -DENABLE_LTO_RELEASE=OFF
cmake --build build -j4
tools/ncard/boot/build.sh
```

The final command needs devkitARM and ndstool for the boot guest. Direct launcher
tests can run without that guest. Check dependencies with `ldd build/melonDS`.
It uses Qt 6 Widgets and Multimedia, SDL2, ENet and FAAD2. The scripts need
Bash, gcc, g++, mtools and Python 3. For the automated GUI test also install
xvfb, xauth, xdotool, ImageMagick and the Qt xcb platform plugin.

Supply your own XuluMenu and XuluDisk builds. The following commands expect
both in the current directory. Use new directory names for each new image.

```sh
tools/ncard/test.sh
tools/ncard/smoke.sh demo ./xmenu.dat ./XuluDisk.nds
tools/ncard/run.sh demo ./XuluDisk.nds
```

The smoke test puts a second copy of XuluDisk in Games as a selectable entry,
boots through XuluDisk twice and checks a favorite saved by XuluMenu.
See demo/first.png, second.png and the corresponding logs. The interactive
runner uses arrows, A/B/X/Y, L/R, S for Select and T for Start. It keeps
a separate emulator profile inside each image directory.

## Create a library

```sh
MIB=256 PAGES=128 CLUSTER=32 NC_MENU=./xmenu.dat \
  tools/ncard/create.sh lab ./Games/*.nds
tools/ncard/run.sh lab ./XuluDisk.nds
# Alternatively start XuluMenu directly
tools/ncard/run.sh lab ./xmenu.dat
```

For a private NRIOB01 backup use NC_INFO, NC_MAIN and NC_SPARE together to select the recorded chip ID, size and geometry. Without this metadata the generator accepts 128, 256, 512, 1024 or 2048 MiB, 64 or 128 pages per
erase block and 32 or 64 KiB clusters, subject to formatter limits. For
banked tests also set NC_BANKS to your own stock XMenu file at creation and
pass matching .4MB and .SAV files as additional arguments. This seeds
DSYSTEM/XMENU.BAK and two synthetic bank records at 00400000 and 00440000.
To replay separated banks, set `NC_BANK_PAIR=3,5` alongside `NC_BANKS`
before creating the virtual cart. The two distinct zero-based slots run
from 0 to 7. The same pair determines both SAVETYPE.SDB addresses and
the pages initialized with ECC. A supplied NC_BANK_WINDOW replaces those
pages, so use the slot numbers from its original registration.
The format sources under format/ come from the XuluMenu / nrioTool
formatter and NAND ECC implementation (GPLv3). The generated volume has
a linear block table by default and no genuine boot firmware. Set NC_REMAP=1 to relocate slot 15 to the last physical slot and reduce the usable zone count.

nand.bin stays read-only. changes.ncs holds NAND and SRAM changes together.
Exit fully before copying an overlay or exporting. Keep the matching base
image and id.txt. A torn or mismatched log is refused. A Linux file lock
prevents simultaneous writers. VOLATILE=1 runs from the untouched base
and discards changes on exit. Use Lab 12 checkpoints for manual restoration.
Each restore creates a new branch when using a persistent overlay. fat.bin is the initial staging file.

To inspect a generated volume after closing the emulator, use a fresh output path.
The exporter assumes the generator's layout. Do not use it on real dumps.
Keep assertions enabled for all test utilities.

```sh
g++ -std=c++17 -O2 tools/ncard/export.cpp src/NCard.cpp -o lab/export
lab/export lab/nand.bin "$(cat lab/id.txt)" lab/changes.ncs lab/result.fat
mdir -i lab/result.fat ::Games
fsck.fat -n lab/result.fat
```

The adjacent result.fat.sram contains 256 KiB of virtual save memory.

## Device and fault tests

The backend is disabled unless MELONDS_NCARD points at a raw file with
2048 data bytes and 64 spare bytes per page. Supply MELONDS_NCARD_ID from
id.txt for the correct geometry. MELONDS_NCARD_STATE selects the optional
append-only overlay. Without it, mutations live in memory. Set MELONDS_NCARD_TRACE=1
for sampled stderr traces. Set MELONDS_NCARD_FAIL_PROGRAM or MELONDS_NCARD_FAIL_ERASE
to the one-based attempt number to simulate a single failure on a disposable run.
The runner sets the image, ID and state variables for you.

The device models C1 selection, D1/D0 and C2 NAND operations, D3 FIFO
programming, B7 16 KiB mapping, OOB bytes, save windows and basic SPI.
Unsupported commands may fall through to the regular cart. Timing, bad
block wear, real power loss, USB, physical firmware updates, DSi-specific
behavior and the ASIC's initial power-on sequence remain unverified.
Direct boot starts the supplied launcher. It does not start from block zero.

## Local results

* Tests exercised both erase geometries, mapping boundaries, one-way NAND
  programming, OOB, erase and program failures, SRAM, SPI and overlay reopening.
* XuluDisk launched XuluMenu and the favorite survived a new process.
* Tetris DS wrote a 262144-byte save matching the exported SRAM byte for byte.
* Pokémon Diamond advanced the general save counter from 4 to 5. Both save
  block types validated, the backup matched the original, the pending record
  cleared and the game reloaded the new position. Replaying the pre-write
  overlay reproduced the updated save byte for byte.
* Both game exports showed differing FAT copies under fsck.fat -n. The
  first copy was readable. Secondary tables still matched the initial images.
  The same behavior reproduced with a favorite alone. A separate test-only
  guest wrapper mirrored FAT writes on fresh FAT12 and FAT16 images. Both
  passed fsck.fat -n after two starts. The emulator preserves guest writes
  exactly. Existing images are never repaired. The regular XuluMenu binaries
  do not contain that wrapper. Treat all images as disposable.

Only the host tests and menu smoke test are bundled. Game files, personal
saves, launchers and hardware dumps are excluded.

## New virtual firmware tests

See WINDOWS.md for the small Windows frontend and setup. On Linux run

```sh
tools/ncard/firmware.sh demo ./XuluDisk.nds install-test
tools/ncard/regression.sh new-run ./xmenu.dat ./XuluDisk.nds
```

The host utility uses nrioTool's udisk/updater.c, with test bus callbacks,
to allocate, program and verify up to six 128 KiB chunks starting at 0x80000.
It writes the secondary table at 0x40000, closes and reopens the overlay,
and checks every byte including padding through B7. This is a synthetic
installation test, independent of the physical installer's checks and
initial ASIC boot. Its OOB tags are a test model. The Windows @installed
option loads the mapped executable and enters melonDS direct boot.
The regression script uses new disposable images and injects a failed page
program on attempt 71. It requires about 2 GiB free. STRICT_FAT=1 also
requires clean filesystem checks and is intended for the mirrored guest test.
The optional guest patch applies to the matching XuluMenu sources separately.
It is a diagnostic comparison only, limited to clean synthetic volumes.

## Rebuild

Follow BUILD.md for dependencies. From the repository root run

```sh
cmake -S . -B build-local -DCMAKE_BUILD_TYPE=Release -DENABLE_JIT=OFF \
  -DENABLE_LTO=OFF -DENABLE_LTO_RELEASE=OFF -DUSE_QT6=ON -DUSE_VCPKG=OFF \
  -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG"
cmake --build build-local -j6
MELONDS_BIN="$PWD/build-local/melonDS" tools/ncard/run.sh lab ./XuluDisk.nds
```
