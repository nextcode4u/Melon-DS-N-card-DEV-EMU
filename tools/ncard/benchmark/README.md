# Interpreter switch benchmark

Lab 18 includes an opt-in ARM9 probe. Use an interpreter build without JIT.
For the tested English IREO fixture, set the variable before starting the
emulator. The default Thumb return address is specific to this build of the
game. For a different call site pass its verified link register value with
`--caller 0x...`. The other two addresses come from the exact menu's ELF.

    export MELONDS_NCARD_BENCH=$(python3 tools/ncard/benchmark/measure-switch.py --elf /path/to/XuluMenu/data/dual.elf)
    tools/ncard/run.sh /path/to/cart /path/to/xmenu.dat 2>timing.log
    python3 tools/ncard/benchmark/measure-switch.py timing.log
    unset MELONDS_NCARD_BENCH

Use one console per log and start in the lower bank. The probe measures entry
to return from the command handler. Sector transfer, map construction, save I/O,
and the physical ASIC's own internal delay are outside this measurement.
The report groups same-bank and switched reads and subtracts their medians,
using 33.513982 system ticks per microsecond. The total is that estimated
difference times observed switches. A nonzero exit indicates missing samples,
invalid records or unexpected selection counts. Check game and build addresses
before interpreting a discrepancy. Never use this to estimate wall-clock frame rate.

For the Lab 18 Windows kit use the included Benchmark.cmd with a fresh lab
profile containing the corresponding user-supplied game and menu. The log
should stay local. It contains access offsets. Do not mix launches or restore
checkpoints while recording.
