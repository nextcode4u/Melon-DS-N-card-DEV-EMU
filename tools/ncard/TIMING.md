# Lab 11 timing and FAT checks

## Combined probe

NCardSuite10.dsi is a standalone diagnostic for the DSi SD. Do not install it
as firmware. Use a charged console with power connected and back up the
physical cart before opting in to any writes. Launch with the N-Card inserted.
It measures 128 fast and 128 slow page reads, then waits for a choice.

* B displays the read report without writing.
* Holding L and R and tapping A authorizes one normal filesystem test on the
  physical N-Card. It creates a new NCTEST.TMP in the root, writes 32 KiB,
  closes, reopens and verifies the contents, then removes the file. The
  driver can program and erase many physical pages as part of that operation.
  This carries normal filesystem and power-loss risks. Do not interrupt it.
  A pre-existing file, pending save or ambiguous save journal blocks the
  file test. If an error leaves NCTEST.TMP, preserve it for inspection.

Photograph the complete final screen, including the ID. Ticks is the median
of the estimated operation durations. Each duration is the midpoint between
the final busy poll and the first ready poll, timed from command issue.
Gap reports the median width of those brackets. P10 and P90 describe the
sample distribution, with up to 512 samples per operation. Interrupts and
command overhead affect results. A row with no samples is unknown. The
probe does not perform an extra erase to force a measurement.

## Replaying variability

MELONDS_NCARD_TIMING accepts fast[/slow],program,erase. Each field can
be a fixed tick count or a P10:median:P90 triple in nondecreasing order.
Use no spaces. The following is a synthetic regression example only.

    set MELONDS_NCARD_TIMING=650:1070:1460/710:1080:1520,17000:26812:33000,44000:50271:59000
    Trace-Boot.cmd

The model steps through 101 percentiles separately for each operation
and clock, interpolating between the three points and holding the tails
at the outer values. Reset restarts each sequence. This makes runs
repeatable. It cannot reproduce unobserved outliers, exact event order,
or a particular chip's internal timing from three statistics.
No artificial spread is added to the earlier automatic profiles.


The emulator uses the DS system clock to schedule the ready response after
NAND page reads, programs and erases. It tracks the eight-byte command
and the controller's clock divider and read gaps. C2 and status reads see
a busy interval. Early data commands are counted for investigation.

## Lab 10 automatic timing for 2555D5EC

The DSi reported 128 reads at each speed. The fast profile uses 578:994:1514
and the slow profile uses 517:1101:1539 (P10, median, P90). Median gaps
were 104 and 146 ticks, with 10 and 8 polls respectively. These are
estimates of busy time. The DS emulator can give different observed
readings when the same probe is run, due to polling and CPU mode.
Suite 10 measured all four operations with the temporary file test.
The automatic profile now uses the following DSi samples for this chip only.

| Operation | Count | P10 | Median | P90 | Polls | Poll gap |
|---|---:|---:|---:|---:|---:|---:|
| Fast read | 128 | 578 | 994 | 1514 | 10 | 104 |
| Slow read | 128 | 517 | 1101 | 1539 | 8 | 146 |
| Page program | 512 | 6090 | 14202 | 40098 | 137 | 104 |
| Block erase | 10 | 5466 | 40616 | 40618 | 391 | 104 |

A 2 GiB virtual cart running the same test in DS mode on Windows under
Wine returned medians of 1019, 1171, 14235 and 40667 ticks respectively.
The program and erase medians were within 0.3 percent. The erase run
had 13 samples and a P10 of 10695, compared with 10 samples and 5466 on
hardware. Small samples, deterministic ordering, polling resolution and
different filesystems limit the comparison. The measurements are from
one device. This is a calibrated model, not cycle-accurate hardware.

For an explicit timing-only comparison on a different synthetic ID, use
the following override in a Windows command prompt. This keeps the
existing capacity and layout. Normal automatic selection is unchanged
for other IDs, including Sunny Flash.

    set MELONDS_NCARD_TIMING=578:994:1514/517:1101:1539,6090:14202:40098,5466:40616:40618
    Run-NCard.cmd

A retained X4OLD20.BAK is accepted by Suite 10 when SAVETYPE.SDB
registers a valid bank pair and all the other save checks pass.

If a valid pending record is detected, open the installed XuluMenu, wait
for writeback to complete, and relaunch the diagnostic. For a file error
or unrecognized journal keep the files intact. Do not force the test.

## Earlier end-to-end calibration for 2555D5EC

NCardClock.dsi measured 33 reads per speed on one DSi. Lab 7 uses
1070 busy ticks for this ID on automatic selection. The clock probe
reported the following in the DS interpreter on Linux and Windows under Wine.

| Observation | DSi fast | Lab fast | DSi slow | Lab slow |
| --- | ---: | ---: | ---: | ---: |
| Median ready ticks | 1200 | 1242 | 1277 | 1281 |
| Range | 745–1655 | 1241–1242 | 773–1655 | 1281–1281 |
| Median polls | 12 | 12 | 9 | 9 |
| Idle reply ticks | 104 | 112 | 139 | 144 |

The 1070 setting is the midpoint of a tested 1020–1120 band where both
poll medians matched. At 1000 ticks both counts were lower, and at
1140 they were higher. The timing probe includes polling and transfer
overhead, so ready ticks cannot be used directly as the busy interval.
The DS and DSi readings use different execution modes. The physical
spread is not reproduced. Programs and erases retain the prior immediate
ready behavior on this ID because the read-only probe did not measure them.
The emulator applies this profile only when the NAND ID matches exactly.
A default synthetic 256 MiB cart uses a different ID. To try these delays
on a different device profile without changing its geometry, set
MELONDS_NCARD_TIMING=1070,0,0 before starting the emulator.

## Sunny Flash

For NAND ID 2514D3EC, the automatic profile uses 2011, 26812 and 50271
ticks respectively at 33513982 Hz. This is an estimate using 60 microseconds
maximum read, 800 microseconds typical programming and 1.5 milliseconds
typical erase from the [Boot Card technical specification](https://boot-card.com/technical-specification.htm).
The [flash ID database](https://irescuedata.ca/resources/ssd/silicon-motion/sm2242-multi-nand-mptool-l0221/)
lists a matching prefix for Samsung K9G8G08U0M. A prefix cannot verify
the exact component or card-controller timing. Other IDs retain their
prior timing unless explicitly configured.

Set MELONDS_NCARD_TIMING before starting melonDS or Run-NCard.cmd.
Use auto for default selection, off for the previous instant-ready model
or three comma-separated unsigned decimal system tick counts for read,
program and erase. Example in a Windows command prompt

    set MELONDS_NCARD_TIMING=2011,26812,50271
    Trace-Boot.cmd

The sampled trace shows issue and ready ticks, busy polls and early
commands. Direct host fixture operations remain synchronous.

## Timing of interrupted writes

Timed page programming latches the page and its spare bytes on confirm.
Timed erases latch the block address. The emulator publishes the operation
to the overlay at the ready deadline, even if no status poll is sent.
It advances on normal and sleeping system ticks. For a poll spanning
the deadline it samples ready at the modeled response time.

By default a reset, cartridge eject or shutdown before completion discards
the pending operation. See LAB12.md for the optional partial-write model. A completed operation survives reopening the same
overlay. An operation with zero delay remains synchronous. The host
tests cover the boundary on both 64- and 128-page erase blocks.

This is a deterministic interruption model. A real power cut could leave
a partly programmed page, a partly erased block or unreadable metadata.
Do not test power loss on physical hardware. The model does not provide
file-level atomicity or host crash durability. Manual checkpoints include
the virtual cart on a separate branch. SPI save writes are independent of NAND timing.

## Measuring hardware

Run NCardClock.dsi as standalone DSi homebrew from SD with the N-Card in
Slot-1. Do not install the probe as a menu or firmware. It performs no
program or erase operations. It displays 33 timed reads per speed, the
range, median time through the first ready reply, poll count and idle
reply time. Photograph the full screen and note console and cart model.
The ticks include command and software overhead. Do not enter the displayed
total as the raw flash delay. Compare the same probe in melonDS against
hardware at both speeds, varying the read parameter while holding the other
two fixed. Actual program and erase timing requires separate hardware traces
of ordinary operations. The probe cannot measure these by reading.

## FAT

Use the supplied guest binaries for new virtual carts. Existing virtual
carts keep the guest installed when they were created. Rename the old
cart directory to preserve it before building a fresh test image.
The updated menu and disk write each changed FAT12 or FAT16 entry to both
tables through the same cache. Other existing differences are preserved.
Separate table writes cannot be atomic on physical power loss.

For a lab export with a known stale mirror only, use the original staging
file and give a fresh output name on Linux

    python3 tools/ncard/repair-export.py cart/fat.bin cart/result.fat checked.fat

The tool checks the boot sector, requires an unchanged secondary table
matching the originally identical copies, and runs fsck.fat -n on a trial
copy before publishing it. The source images, live overlay and physical
cart are never edited. The output directory must allow hard links.

## Transient raw reads

Set `MELONDS_NCARD_READ_FAULT=3024:8656:2` on a disposable virtual cart
to flip bit 0 of byte 1082 on every second raw read of page 3024. The
three fields are decimal page number, zero-based bit in the 2048-byte
data area (least significant bit first) and positive period. A page read
counts once even across multiple data transfers. Reset restarts the
counter. This works alongside `MELONDS_NCARD_TIMING`.

The fault leaves spare bytes, direct reads, mapped reads and the backing
image intact. Guest repairs can still change the session journal. Use a
fresh journal for each comparison. Physical reader sessions reject this
setting. The period is a test parameter, not a measured error rate.
