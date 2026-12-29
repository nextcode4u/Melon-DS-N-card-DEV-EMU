# EeviCart with the N-Card lab

Use **Check Cart** or the **file browser** in nrioTool to inspect a real N-Card.
The reader supplies NAND pages on demand, including the 64 spare bytes per page.
The emulator handles Slot-1 commands and timing locally.

## Windows x64

1. Extract the kit to a writable folder. Close the EeviCart desktop app and insert the N-Card.
2. Run **Run-EeviCart.cmd** and enter the reader port from Device Manager, such as COM5.
3. Use arrows and A/B to navigate. T is Start, S is Select. Click the lower screen for touch.
4. Close the window before swapping cartridges. After a disconnect, reconnect and start a fresh session.

For a quick check without the emulator, run `EeviProbe.exe COM5`.
To launch directly, run `NCard.exe eevicart:COM5 nrioTool.nds`.
For an automated boot with no window or input, append a frame count such as `700`.
Build with `bash tools/ncard/windows.sh` and place your DSi-capable nrioTool.nds alongside NCard.exe.

## What persists

* The reader resets the slot and checks the DSGB header, NAND ID and addressing. It sends only fixed identification and read sequences. Guest commands never go to USB.
* Virtual NAND changes disappear on exit. Physical SRAM is never read or written. Simulated SRAM starts empty, so pending saves and battery checks do not reflect the actual cartridge. Do not use this session to recover SRAM, verify physical repairs or test physical save retention.
* Windows keeps the virtual SD in `EeviCart-Lab/dsi-lab.img` in the working directory. Files copied to it can contain private data. Use separate folders for separate test runs.
* Persistent cartridge journals and checkpoints are unavailable in reader mode. USB round-trip time affects wall-clock speed. Emulator timing results do not measure cartridge latency.

## Linux

With a locally accessible serial port and an existing lab DSi profile, run from the repository root

    env -u MELONDS_NCARD_STATE -u MELONDS_NCARD_ID MELONDS_NCARD=eevicart:/dev/ttyACM0 MELONDS_NCARD_DSI=1 MELONDS_NCARD_LAB_SD=1 ./build/melonDS /path/to/nrioTool.nds

Check the console for a successful attachment. Close the session on any reader error.
The standalone probe builds with `g++ -std=c++17 -O2 tools/ncard/eevi-probe.cpp -o EeviProbe`.
Run `bash tools/ncard/test.sh` for the virtual cartridge and simulated serial tests.

Tested on ECR01 firmware 0.7.0 with a 2 GiB N-Card. Other models and firmware versions need verification.
See the [EeviCart serial protocol](https://github.com/Eevitronics/eevicart-serial-api/blob/main/PROTOCOL.md).
