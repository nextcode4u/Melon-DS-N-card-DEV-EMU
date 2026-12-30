# N-Card Lab 13 boot tests

BootLab.nds is a purpose-built emulator guest. Do not install it on a cart.
The emulator starts the guest using melonDS direct boot. The guest drives
the Slot-1 interface from emulated ARM9 and ARM7 code. It reads the NAND
header window, issues 66 and three C1 commands, reads the primary table
through B7, loads the two processor sections and signals the shared handoff.
The primary table can point straight to XuluDisk or to safe mode. In the
latter case the actual archived safe-mode program chooses the secondary
map and returns to the guest. The model retains the selected map on this
return and clears it on a device reset.

The command order and shared-memory handoff are based on the project's
paired ExpressCard and DS Linker capture notes and host reconstruction.
The 0x400 header window, spare mirrors, masked halves and 0xc00 prefix
come from those observations. Unobserved gaps read FF. The guest reads
the ARM7 window to choose the 0x11 or 0x19 handoff variant. This extra read
is a modeling choice. Both board setup words are supported independently
of erase geometry. The generated direct profile uses a prefilled primary
map for the first six sequential payload allocations.

The initial retail console boot, original first-stage code, ASIC logic and
cycle timings are outside this model. The loader uses its own stacks and
bounded section copies. It models small private ARM7 wait stubs with its
resident loop. The interpreter models the FreeBIOS ARM9 SWI 0 return
to 0x02320020. During the primary-to-secondary map transition and the stock uDisk
1.45 transition from the secondary map to the menu map at `0x200000`,
the guest can instead wait on SWI 0 at 0x027ffe04 until ARM7 replaces
the vector with 0x023fee00. Lab 4 models this reset using the observed
vector and a reset control-register value, and moves the old 16 KiB
DTCM region descriptor with the TCM when it moves from 0x0b000000 to
0x00800000. These are emulator compatibility assumptions. No firmware
bytes are patched. They are scoped to boot mode with an attached
N-Card and no recognized native ARM9 BIOS. MELONDS_NCARD_STRICT=1
disables the two legacy adjustments for comparison. Other BIOS reset
side effects and exact timing remain unverified. The guest can display red on an invalid header,
transfer timeout, unsupported memory range or entry point. No automatic
secondary fallback is used on that path.

## Run on Linux from the melonDS root

The binary kit includes BootLab.nds. Source builds require devkitARM and
ndstool to run tools/ncard/boot/build.sh. See ../README.md for dependencies.

```sh
tools/ncard/power.sh lab xmenu.dat XuluDisk.nds
tools/ncard/run.sh lab @power
COLD_BOOT=1 tools/ncard/smoke.sh trial xmenu.dat XuluDisk.nds
```

On a new virtual cart, power.sh stages a disposable install, then boots
it. Supply additional files after XuluDisk.nds to seed Games. Set
PREPARE_ONLY=1 to create the cart without opening the emulator. To compare
a stalled boot with the verified secondary readback, use
`tools/ncard/run.sh lab lab/installation/readback.nds`.
For a private cart profile, supply a matching main/spare pair at creation.

```sh
MIB=256 PAGES=128 NC_MAIN=block0/main.bin NC_SPARE=block0/spare.bin \
  tools/ncard/power.sh replay xmenu.dat XuluDisk.nds
```

Add NC_INFO=block0/backup.info to validate the pair and use its reported
NAND ID, size and page count for a single Linux power.sh replay.
This copies block zero onto a synthetic filesystem. Test copies of
XuluDisk and XuluMenu are supplied separately. Cart geometry, later
blocks, wear and existing saves are not reconstructed from block zero.
Use only trusted, matching backups. Keep full originals separately.

## Automated replay

```sh
xvfb-run -a -s '-screen 0 680x620x24' python3 tools/ncard/boot/matrix.py \
  path/to/zip-directory xmenu.dat XuluDisk.nds results
```

The runner groups archives by recorded capacity and erase geometry.
It validates each NRIOB01 pair or reference manifest, then builds a
synthetic filesystem and verifies a fresh XuluDisk install for each
geometry. Each profile supplies its own block zero and chip ID.
If a basic pair lacks a manifest, the runner marks its assumed ID
explicitly. The private input archives remain read-only. Guest writes
are volatile. A direct XuluDisk launch provides a baseline per geometry.

For the seven banner-stripped 64-page samples with a shared spare and
documented chip IDs, the original target payload is missing. The runner
uses the supplied XuluDisk image at their sequential primary-map targets
and reports them separately as stripped. This checks the route and map,
not the original wrapped firmware, banners or games.

The boot gate requires the expected ID, primary map, two browser setup
sequences, frame 240, no early NAND command and a screenshot within
1000 pixels of the matching baseline. ImageMagick compare is required.
The tolerance allows clock text and small UI differences. Add --strict
to disable the two legacy handoff adjustments. An error or incomplete
case yields a nonzero result. The temporary image is discarded. Logs,
filenames and screenshots may identify personal files.

## One safe-mode image for both ARM7 handoff words

This emulator-only experiment holds the safe-mode ARM9, stock uDisk 1.45
and XuluMenu constant. The 56-byte body in `dual-wait.s` ignores bit 27
of the word at `0x027ffe60` and requires all other bits to match
`0x1118027E`. Thus only `0x1118027E` and `0x1918027E` release the wait.
It loads the entry point at `0x027ffe34`. The surrounding ARM7 relocation
code stays unchanged. The image is constructed inside a temporary test
cart and never exported as installable firmware.

The default lab ARM7 already accepts both words. To avoid using that as
evidence, the runner puts each capture's original single-word wait loop
in a temporary copy of BootLab. It runs the matching and wrong stock
images as controls for each word, then tries the same dual image on all
eligible primary maps. The guest still models the original ARM9 first
stage, deriving its signal from the boot records. The tests assume those
records agree with the hardware's actual signal.

From this directory, use a local block-0 archive, the XuluMenu 1.6
`xmenu.dat`, nrioTool 2.3's source-tree `assets/starter.zip` and the
[1918027E conversion image](https://raw.githubusercontent.com/nextcode4u/flashcart-guides/bf1525c83436bc1555350d769b1af4d9915742ed/docs/assets/ncard/1918027E/safe-replacement.nds).
Build the emulator first. Use devkitARM, ndstool, Unicorn for Python,
mtools, a C compiler, Xvfb and ImageMagick.

```sh
./build.sh
python3 wait-test.py /path/to/1918027E/safe-replacement.nds
xvfb-run -a -s '-screen 0 256x403x24' python3 universal.py \
    /path/to/block0-archive /path/to/xmenu.dat /path/to/starter.zip \
    /path/to/1918027E/safe-replacement.nds results
```

Check the screenshots alongside `results.csv`. The trace looks for the
secondary map, the uDisk reset vector and repeated cart initialization.
A wrong image must remain in the ARM7 wait loop. Only 128-page captures
with eight consecutive primary entries starting at `0x20000` participate.
The runner substitutes the safe-mode region and uses a synthetic 128 MiB
filesystem with 64 KiB clusters. It tests normal boot only. It does not
validate a real cartridge's capacity, USB recovery, a physical update,
or a cart with different firmware requirements.

nrioTool 2.3 checks the original ARM7 signature and rejects this prototype.
Keep using the matching stock handoff for physical conversions.

In the December 30, 2026 run, the same candidate (SHA-256
`fa0034797cab3da4100528b91f1923c3ec5883f0164e9e7bde26a3de8fdbcb58`)
reached the menu on 18 eligible block-0 captures from DLDI-REA-Decomp
commit `95328c6`. Seventeen used the 19 handoff and one used 11. Both
matched controls booted and both deliberately mismatched controls stalled.
The captures include duplicate boot code. They do not represent 18
independently verified hardware revisions.
