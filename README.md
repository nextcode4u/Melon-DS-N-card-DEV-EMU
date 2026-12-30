# N-Card development emulator

This [melonDS](https://github.com/melonDS-emu/melonDS) fork emulates an N-Card in Slot-1. Use the **N-Card** branch to test launchers, save handling and recovery without writing to a physical cartridge.

## Download

Get the [latest N-Card Lab release](https://github.com/nextcode4u/Melon-DS-N-card-DEV-EMU/releases/latest) for Windows x64 or Linux x86-64. Open **N-Card** in melonDS or press **Ctrl+Shift+N**. The release includes XuluMenu, XuluDisk and nrioTool. Bring your own games and saves.

On Linux, enable **Allow executing file as program** in the AppImage properties. The build targets Ubuntu 24.04 or a compatible recent distribution. On Windows, only the Explorer mount needs WinFsp.

## Start here

- [Use the built-in N-Card tools](tools/ncard/GUI.md)

- **Windows** — [Set up a virtual cart](tools/ncard/WINDOWS.md).
- **Linux** — [Build and launch](tools/ncard/GUIDE.md#start-here).
- **Testing** — [N-Card lab guides](tools/ncard/README.md).

Use disposable images and keep your original dumps and saves separate. Physical writes are experimental. Back up the cart first. Virtual NAND saves and emulator timings still need independent hardware validation.

[Upstream project notes and credits](MELONDS.md) · [GPL license](LICENSE) · [External licenses](MELONDS.md#external)
