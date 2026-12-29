// SPDX-License-Identifier: GPL-3.0-or-later
// Host test of nrioTool's allocation loop against virtual Slot-1 NAND.
#include "bus.h"
#include "output.h"
#include <vector>
#include <algorithm>
#include <filesystem>
extern "C"
{
#include "format/updater.h"
}
constexpr unsigned chunk = UDISK_ALLOCATION_BYTES;
#ifdef NCARD_CUT_TEST
struct PowerLoss
{
};
static unsigned ordinal, stopAt;
static void cut(Bus &b, Byte op)
{
    Byte c[8] = {0xd1, 0x61, op};
    b.dev->StartTimed(c, b.buf, 4, 0, 0xa7000000);
    b.dev->Reset();
    throw PowerLoss{};
}
#endif

static void program(void *ctx, uint32_t addr, const Byte *data, bool erase)
{
    auto &b = *static_cast<Bus *>(ctx);
    unsigned row = addr / 2048;
    if (erase)
    {
#ifdef NCARD_CUT_TEST
        if (++ordinal == stopAt)
        {
            b.raw(0x60);
            b.cmd(0xd1, 0x53, row);
            cut(b, 0xd0);
        }
#endif
        b.erase(row);
        b.raw(0x70);
        b.data(4);
        if (b.buf[0] != 0xc0)
            return;
    }
    for (unsigned page = 0; page < 64; page++, row++)
    {
        b.raw(0x80);
        b.select(row);
        Byte spare[64];
        memset(spare, 255, 64);
        for (int i = 0; i < 4; i++, data += 512)
        {
            Byte c[8] = {0xd3};
            c[7] = data[0];
            memcpy(b.buf, data + 1, 511);
            b.buf[511] = 255;
            assert(b.dev->Start(c, b.buf, 512) == 1);
            b.dev->Finish(c, b.buf, 512);
            Byte ecc[3];
            udisk_payload_ecc(data, ecc);
            for (int j : {4, 8, 12})
                memcpy(spare + i * 16 + j, ecc, 3);
        }
        for (int i = 0; i < 64; i += 4)
        {
            uint32_t word;
            memcpy(&word, spare + i, 4);
            b.cmd(0xd1, 0x44, word);
        }
#ifdef NCARD_CUT_TEST
        if (++ordinal == stopAt)
            cut(b, 0x10);
#endif
        b.raw(0x10);
        b.raw(0x70);
        b.data(4);
        if (b.buf[0] != 0xc0)
            return;
    }
}
static uint32_t sum(void *ctx, uint32_t addr)
{
    auto &b = *static_cast<Bus *>(ctx);
    uint32_t sum = 0;
    for (unsigned p = 0; p < 64; p++)
    {
        b.raw(0);
        b.select(addr / 2048 + p);
        b.raw(0x30);
        for (int sector = 0; sector < 4; sector++)
        {
            b.data(512);
            sum += udisk_byte_sum(b.buf, 512);
        }
    }
    return sum;
}
#ifndef NCARD_CUT_TEST
int main(int argc, char **argv)
{
    if (argc != 6)
    {
        puts("firmware BASE ID NEW_OVERLAY INPUT.NDS NEW_READBACK.NDS");
        return 2;
    }
    if (std::filesystem::exists(argv[3]) || std::filesystem::exists(argv[5]))
    {
        fputs("Overlay or readback already exists. Use a new cart folder.\n", stderr);
        return 2;
    }
    unsigned id = std::stoul(argv[2], nullptr, 0);
    std::ifstream f(argv[4], std::ios::binary | std::ios::ate);
    if (!f || f.tellg() < 512 || f.tellg() > 6 * chunk)
    {
        fprintf(stderr, "Cannot read %s or size outside 512 to 786432 bytes.\n", argv[4]);
        return 2;
    }
    unsigned bytes = f.tellg();
    f.seekg(0);
    std::vector<Byte> rom((bytes + chunk - 1) / chunk * chunk, 255), map(chunk), result(rom.size());
    assert(f.read((char *)rom.data(), bytes));
    Bus b{NCard::Open(argv[1], id, argv[3])};
    if (!b.dev)
    {
        fprintf(stderr,
                "Cannot open virtual NAND %s or overlay %s. Check geometry, permissions and open "
                "sessions.\n",
                argv[1], argv[3]);
        return 2;
    }
    udisk_update_io io{&b, program, sum};
    assert(udisk_install_payload(rom.data(), rom.size(), (id & 0x20000000) ? 0x40000 : 0x20000,
                                 map.data(), &io) == UDISK_UPDATE_OK);
    b.dev.reset();
    b.dev = NCard::Open(argv[1], id, argv[3]);
    if (!b.dev)
    {
        fprintf(stderr,
                "Cannot open virtual NAND %s or overlay %s. Check geometry, permissions and open "
                "sessions.\n",
                argv[1], argv[3]);
        return 2;
    }
    std::vector<Byte> table(chunk);
    assert(b.dev->Read(0x40000, table.data(), chunk) && table == map);
    b.control(0x07000000);
    b.control(0x08040000);
    b.control(0x09000000);
    for (unsigned a = 0; a < result.size(); a += 512)
    {
        Byte c[] = {0xb7, Byte(a >> 24), Byte(a >> 16), Byte(a >> 8), Byte(a), 0, 0, 0};
        assert(b.dev->Start(c, result.data() + a, 512) == 0);
    }
    assert(result == rom && b.dev->Unknown == 0);
    FILE *out = new_output(argv[5]);
    if (!out)
        return 2;
    if (fwrite(result.data(), 1, bytes, out) != bytes || fclose(out))
        return output_error(argv[5]);
    puts("PASS firmware allocation, cold secondary map and B7 payload verification");
    return 0;
}

#endif
