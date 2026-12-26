// SPDX-License-Identifier: GPL-3.0-or-later
// Only volatile synthetic 128 MiB images. Exercise the guest formatter through the bus.
#include "bus.h"
extern "C"
{
#include "format/format-native.h"
}
static Bus bus;
static unsigned pages;
// Drop the bus after a completed operation, then retry from a reset
// controller with the partially formatted medium still present.
static udisk_native_format_stage stage, cut;
static bool offline;
static void progress(void *, udisk_native_format_stage next, uint32_t, uint32_t) { stage = next; }
static bool ok()
{
    bus.raw(0x70);
    bus.data(4);
    return bus.buf[0] == 0xc0;
}
static bool readRecord(void *, uint32_t row, Byte *record)
{
    if (offline)
        return false;
    bus.readRecord(row, record, record + 2048);
    return !bus.dev->Unknown;
}
static bool erase(void *, uint32_t row)
{
    assert(row >= 64 * pages - 1024 && row % pages == 0);
    if (offline)
        return false;
    bus.erase(row);
    if (stage == cut && stage == UDISK_FORMAT_ERASE)
        offline = true;
    return ok();
}
static bool program(void *, uint32_t row, const Byte *record)
{
    assert(row >= 64 * pages - 1024);
    if (offline)
        return false;
    bus.programRecord(row, record, record + 2048);
    if (stage == cut)
        offline = true;
    return ok();
}
int main(int argc, char **argv)
{
    assert(argc == 3);
    unsigned id = std::stoul(argv[2], nullptr, 0);
    pages = id & 0x20000000 ? 128 : 64;
    udisk_native_format_io io{nullptr, readRecord, erase, program, progress};
    for (int mode : {0, 1, 2, 3, 4, 5})
    {
        setenv("MELONDS_NCARD_BAD_BLOCK", "65", 1);
        bus.dev = NCard::Open(argv[1], id);
        assert(bus.dev);
        udisk_native_format_report report{};
        uint32_t lba = 0;
        const unsigned sectors = 128 * 2048;
        if (mode >= 3)
        {
            cut = mode == 3 ? UDISK_FORMAT_ERASE : mode == 4 ? UDISK_FORMAT_FAT : UDISK_FORMAT_MAP;
            assert(!udisk_native_quick_format(&io, sectors, pages, &report));
            assert(offline);
            bus.dev->Reset();
            cut = UDISK_FORMAT_CHECK;
            offline = false;
        }
        bool done = mode == 0 || mode >= 3 ? udisk_native_quick_format(&io, sectors, pages, &report)
                    : mode == 1
                        ? udisk_native_aligned_32k_format(&io, sectors, pages, &report, &lba)
                        : udisk_native_full_format(&io, sectors, pages, &report);
        if (!done)
            fprintf(stderr, "format failed stage %d page %u\n", report.stage, report.page);
        assert(done && report.stage == UDISK_FORMAT_COMPLETE && report.bad_blocks == 1);
        assert(!bus.dev->Unknown && !bus.dev->Wear(65 * pages));
        bus.dev->Reset();
        Byte table[128], boot[512];
        assert(bus.dev->Read(report.map_address, table, sizeof table));
        for (unsigned i = 0; i < 64; ++i)
        {
            unsigned address = ((unsigned(table[2 * i]) << 8) | table[2 * i + 1]) << 16;
            assert(address != 65 * pages * 2048 && address >= 64 * pages * 2048);
            if (i == 15)
                assert(bus.dev->Read(address + pages * 1024, boot, 512));
        }
        assert(boot[510] == 85 && boot[511] == 170 && boot[11] == 0 && boot[12] == 2);
        // Read both FATs through the published physical table, including
        // clusters crossing the half-block offset of the volume start.
        auto sector = [&](unsigned lba, Byte *out)
        {
            unsigned physical = 62 * pages + lba;
            unsigned slot = physical / (pages * 4);
            assert(slot < 62);
            unsigned address = ((unsigned(table[2 * slot]) << 8) | table[2 * slot + 1]) << 16;
            assert(bus.dev->Read(address + (physical % (pages * 4)) * 512, out, 512));
        };
        unsigned reserved = boot[14] + 256u * boot[15];
        unsigned length = boot[22] + 256u * boot[23];
        assert(boot[16] == 2 && length && reserved);
        for (unsigned i = 0; i < length; ++i)
        {
            Byte a[512], b[512];
            sector(reserved + i, a);
            sector(reserved + length + i, b);
            assert(!memcmp(a, b, sizeof a));
            if (!i)
                assert(a[0] == boot[21] && a[1] == 255);
        }
        if (mode == 1)
            assert(boot[13] == 64 && lba && !(lba % 32));
        else
            assert(boot[13] == 128);
        printf("PASS %s, %u pages/block, %u KiB clusters, rejected block 65, verified BPB and FAT "
               "mirrors after reset\n",
               mode == 2   ? "full"
               : mode == 3 ? "retry erase"
               : mode == 4 ? "retry FAT"
               : mode == 5 ? "retry map"
                           : "quick",
               pages, boot[13] / 2);
    }
}
