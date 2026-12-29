# Lab 16 • XuluMenu compatibility tests

The Windows kit contains development builds of XuluMenu and the virtual N-Card emulator. Extract to a new writable folder. Use Run-NCard.cmd for the DS route and Run-DSi.cmd for DSi direct launch. Keep your previous cart folder separate. No test ROMs, personal saves or physical dumps are included.

## Action Replay in DS mode

For the current launcher, place an unpacked R4 database at DSYSTEM/usercheat.dat or DSYSTEM/usrcheat.dat. Use X then Y to choose codes for the highlighted game. A toggles a code and Start saves the list. Select then Start clears it. The emulator regression supplies a synthetic database in the virtual cart. DS and native DSi selections are independent.

## Linux automation

Follow the [lab setup](README.md) and [DSi notes](DSI.md). Build XuluMenu with its regular and AR loaders. Use an nrioTool tree with its matching XuluMenu dependency. Python must be able to import Unicorn and the existing trace_banked fixture. Include the ARM toolchain on PATH. Keep private fixtures outside Git. The runner reads absolute paths or paths relative to the JSON file.

    python3 tools/ncard/compatibility.py local.json new-results

To run only a subset append one or more of the following switches

    --group integration
    --group library
    --group software
    --group release
    --group recovery
    --group action-replay
    --group writeback

Use matching XuluMenu and nrioTool trees. The recovery group includes FAT16 reconstruction, probe policy, USB handoff and simulated legacy format tests. Set `legacy_dump` in the local JSON to a private DS-Linker main-data capture for the additional read-only browser replay.

With `library_dir` configured, set `region_saves` to true to replay SDK5 storage and both 4 Mbit bank geometries for the supported Black 2 and White 2 images. This needs the stock menu, built launcher and ELF files and at least one supported complete image. Check the log for absent regions and rejected records. This exercises the save routines without running a playthrough.

Each group requires xulu, disk and stock. Other inputs depend on the group. The runner keeps per-test logs and results.json. Failures return a nonzero status after the remaining groups run. The existing release tests keep checks.txt and a paired profile table in lab/. A failed setup or missing dependency must be investigated before using results.

Example local.json

```json
{
  "xulu": "XuluMenu",
  "disk": "XuluDisk.nds",
  "stock": "XMENU.BAK",
  "nrio": "nrioTool",
  "tool": "nrioTool.nds",
  "profiles": "profile-zips",
  "banks": "seeded-bank-cart",
  "diamond": "ADAE.nds",
  "save": "ADAE.SAV",
  "full": "VPFV.nds",
  "trimmed": "trimmed/VPFV.nds",
  "enhanced": "V2GV.nds",
  "save_cart": "writeback-cart",
  "pending": "before-writeback.ncs",
  "expected": "expected.SAV"
}
```

- Software checks exercise parsers, linked CPU code and storage models. The native banking replay checks the save adapter with a compatible SDK layout. It does not imply a game can complete startup.
- Release checks run the [Lab 15 matrix](LAB15.md), plus first-time provisioning for both erase geometries. Use the [bank setup guide](banks/README.md) to prepare a compatible seeded cartridge. First-time provisioning runs independently on new disposable carts.
- Recovery runs automatically when the JSON includes `safe`, the path to a patched safe-mode test fixture. Set `previous_disk` to the prior release for upgrade checks. The tests use host storage and simulated NAND. To replay a separate Sunny Flash capture, supply NRIO_SUNNY_CAPTURE and NRIO_SUNNY_REPLACEMENT to the host process. Keep the patched baseline separate from the replacement candidate.
- The Action Replay check uses a DS-mode Diamond fixture with separate 512 KiB save and stock menu. The embedded test code reads a word and writes its current value back on A. An opt-in emulator trace checks actual ARM7 stores. The second launch clears the selected code and repeats the button press. Check the screenshots alongside the logs. This is a runtime smoke test, not a gameplay cheat.
- Writeback uses a matching pending overlay and known before/after save files. It checks battery loss, bit decay and healthy writeback in separate branches.

## Input replay

MELONDS_NCARD_KEYS accepts a comma-separated list of decimal frame numbers and hexadecimal DS button masks. For example, 360:080,420:001 presses Down then A. Each press lasts six emulated frames. Replay requires a virtual N-Card. MELONDS_NCARD_AR_TRACE enables the Diamond test probe for stores at 02000FF0 originating within the AR engine. Both options are off by default.

Windows command scripts use the regular guest workflow. The automated suite runs under Linux. Hardware SD writes, live retail NAND saves, full DSi system boot and native DSi gameplay are outside these checks.
