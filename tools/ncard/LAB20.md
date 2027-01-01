# N-Card Lab 20

Use the matching XuluMenu binaries and a disposable virtual cart. Keep a complete backup before changing versions. A journal with retail NAND records requires a compatible emulator. Keep the base image, ID and journal together. A volatile run does not persist progress.

## Retail NAND

The virtual controller selects a profile from the mapped title code, unit, capacity and region start. The launcher checks the resulting B8 identity. This is a software extension. No physical N-Card has demonstrated this protocol. Avoid launching NAND-save games on hardware.

| Code | Image size | Checks completed |
| --- | ---: | --- |
| UXBP | 8 MiB | Protocol, stage name after tutorial and restart, export and import |
| UORP | 16 MiB | Protocol, setup after restart, export and import |
| UORE | 16 MiB | Protocol and startup |
| UORJ | 16 MiB | Synthetic protocol |
| AXBJ | 8 MiB | Synthetic protocol |
| USKV | 64 MiB | Synthetic protocol only, requires native DSi for launch |

Each code has one save per virtual cart. Revisions of a code share data. Use separate carts for independent saves. NAND pages live in changes.ncs under keys 0x40000000 | (slot << 16) | page. The final 128 KiB are generated identity space. A standard .SAV or .4MB marker on the virtual FAT volume cannot replace these records.

Imported saves omit fully erased pages from the journal after page zero.
A blank image still counts as an existing save. Export always produces
the full image size, including the generated identity area.

## Offline transfer

Imports and exports use a sibling `.part` file. The tool reopens and
checks the contents before publishing the requested filename. If an
interrupted transfer left a partial file, keep the original and retry
with a new output name. Never use a partial journal for gameplay.

Exit the emulator before using RetailSave. Export to a new file.

    RetailSave.exe export cart UXBP stage.sav

For import, make a fresh compatible cart with a valid changes.ncs and no save for that code. Close the emulator. Make a separate directory named restored and copy the fresh cart's nand.bin, id.txt and other launcher settings into it, excluding changes.ncs. Run this command from the kit directory.

    RetailSave.exe import fresh UXBP stage.sav restored/changes.ncs

Use the restored folder only after the tool reports verification. If it fails, leave the original cart intact and use a new output path on retry. The program checks exact size and verifies the writable region after reopening. It cannot identify a different game's same-size data. A successful transfer preserves the writable bytes and regenerates the protected tail. Never replace a working journal with a partial output.

## Native dual maps

Select native mode on a DSi launch for supported complete Black 2 or White 2 revision-zero layouts. The game needs its normal bank resources. DS uses .SAV and native uses .dsi.SAV. For enhanced dumps missing ARM9i or ARM7i, confirm DS mode for one launch only when the DS program and layout pass. A DSi-exclusive game has no DS fallback.

## Reviewing unknown behavior

Enable MELONDS_NCARD_TRACE=1 and MELONDS_NCARD_ACTIVITY=1 for one session. Run `python trace-review.py timing.log` on the redirected log. The JSON counts requested C1 selections, changed requests, logged retail commits and diagnostic samples. Counts of requested slots cannot establish which requests the physical controller accepts. Exception logging may be sampled. Use benchmark/measure-switch.py for actual instrumented handler calls.

MapProbe9 returned aliases for seven shifts on 2555D5EC. MapProbe11 confirmed the four high entries on the shared block. The regression suite exercises these cases with separate sentinels. Existing timing samples cover specific NAND operations. Controller switch latency, out-of-range reads and concurrent traffic still need independent captures. The model keeps reporting unknowns and leaves hardware timing unchanged.
