# N-Card Lab 12

## Checkpoints

Use F5 to save and F8 to restore in the Windows lab window. One checkpoint
is held in memory until the program closes. On the Linux Qt frontend use
Shift+F1 to save slot 1 and F1 to restore it. Use the same launcher and
base image. Earlier emulator states do not include the required NCRD data.
A state contains private save data. Use only trusted local states.

Each checkpoint covers the console, current Slot-1 transfer, NAND page and
spare data, erased blocks and counts, SRAM, SPI, pending commands, timing
sequence and fault settings. On a successful restore the active session
continues in a fresh changes.ncs.fork-N file beside the original. The
console log names it. The original file is left alone. A fork is a full
write overlay, not a running CPU checkpoint. By default the next cold
start opens changes.ncs. To cold-start the first restored branch on Windows
run these commands in the extracted folder

    set MELONDS_NCARD_FORK=1
    Run-NCard.cmd

Clear the variable with `set MELONDS_NCARD_FORK=`. On Linux prefix the normal
run.sh invocation with `MELONDS_NCARD_FORK=1`. A further restore while
running a fork creates a nested suffix. Keep matching nand.bin and id.txt
with all branches. If starting from a nested branch, copy it as changes.ncs
in a new directory with copies of the matching base files. A volatile
session remains RAM-only. The state limit is 256 MiB of cartridge data
and one million completed erase records. Every restore can consume disk
space. Avoid automatic rewind and close other instances before testing.
Checkpointing is unavailable while a simulated USB writer is attached.

## Fault injection

Use a disposable virtual test folder. Keep the original N-Card and SD
disconnected. Settings are environment variables read when a session starts.

* MELONDS_NCARD_WEAR_LIMIT=N rejects the next erase of any block with N
  completed erases. Zero or unset disables it. Counts follow the overlay
  across cold starts. The initial physical wear of the base is unknown.
* MELONDS_NCARD_CUT_PERCENT=50 keeps the first half of a pending operation
  on device reset, NAND reset, ejection or orderly shutdown. Values 1–99
  are percentages. A program changes that prefix of the 2048 data bytes
  and leaves the previous ECC and spare bytes. An erase clears the first
  corresponding number of whole pages, rounded up. Zero or unset retains
  the entire previous contents. The operation must still be busy. A hard
  host process kill cannot run this simulation.
* MELONDS_NCARD_FAIL_PROGRAM and MELONDS_NCARD_FAIL_ERASE still select a
  single attempt by its one-based ordinal. Configure nonzero delays to
  exercise the interruption window on profiles with instant-ready timing.

These are deterministic stress cases. Neither the prefix pattern nor the
failure threshold predicts an individual physical chip. No physical power
cut is needed or recommended.

## Virtual Slot-2 USB writer

On Windows create a virtual cart using Run-NCard.cmd, close the emulator,
then launch Test-USB.cmd. Leave XuluDisk.nds next to it. The script runs
the supplied guest twice, first with D12 and then D14. It replaces
cart/usb-d12.log and cart/usb-d14.log. Both tests use only the initial
synthetic NAND in memory. They do not open the persistent overlay.

A scripted USB host reads the device and configuration descriptors, sets
the address and configuration, then exercises mass storage INQUIRY,
READ CAPACITY and READ(10) of LBA 0. In round-trip mode the host toggles
a byte of the synthetic FAT volume serial in RAM, sends WRITE(10),
checks all 512 readback bytes, checks the status and requests eject.
There is no PC drive, physical USB passthrough or real dongle access.
This exercises register accesses, interrupts, endpoint FIFOs and command
responses for the tested guest. It does not emulate all USB transactions,
electrical timing, host OS quirks, arbitrary devices or true transfer speed.

For the full Linux integration regression use a new directory

    tools/ncard/session.sh test-run ./xmenu.dat ./XuluDisk.nds

This requires the smoke-test dependencies and dosfstools. For a single
read-only host sequence, use MELONDS_NCARD_USB=d12 or d14 with a direct
XuluDisk launch. For the write/readback test also set VOLATILE=1 and
MELONDS_NCARD_USB_TEST=1. Never apply lab overlays to a real cart.

## Limits

The boot guest reconstructs observable behavior after direct boot. The
original electrical startup, exact timing of every ASIC command, DSi mode
and real long-term flash wear are not validated. Timing estimates from
one cart should not be generalized to other boards. See TIMING.md and
boot/README.md for the scope of those measurements.
