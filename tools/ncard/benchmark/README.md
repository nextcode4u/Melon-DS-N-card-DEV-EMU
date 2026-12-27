# Optional N-Card switch benchmark

This instrumented interpreter trace is specific to the English IREO test fixture and XuluMenu 1cd8a3a. Check the linked issue and select_word addresses and the SDK return address before using another build. Use one emulated console per process.

In a disposable checkout of the N-Card branch, run the following from the repository root.

    git apply tools/ncard/benchmark/measure-switch.patch

Rebuild the emulator with the JIT disabled. Run the test using local copies of your own files. Capture stderr to a log. Set MELONDS_NCARD_TRACE=1 to include C1 command counts for the recorded 0x300000 and 0x320000 slots.

    python3 tools/ncard/benchmark/measure-switch.py timing.log

Each row reports bank, selection command count (0 or 4), sample count, minimum, median and maximum system cycles, and median microseconds. The sum includes the entire handler for switched reads. Subtract same-bank setup time to estimate incremental overhead. The selection count can include startup checks. Discrepancies compare the observed command counts to the expected bank transitions.

Timing covers handler entry through return, excluding the sector transfer. The figures are emulator estimates. The physical ASIC's internal selection latency remains unmeasured.
