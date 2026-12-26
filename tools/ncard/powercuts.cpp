// SPDX-License-Identifier: GPL-3.0-or-later
// Interrupt each virtual confirm, then reinstall from the start. Only runs
// against a private memory overlay. No write access to an input file.
#define NCARD_CUT_TEST
#include "firmware.cpp"
#include <cstdlib>

static std::vector<Byte> window(Bus &b)
{
    std::vector<Byte> bytes;
    bytes.reserve(640 * NCard::Record);
    for (unsigned page = 0; page < 640; ++page)
    {
        b.raw(0);
        b.select(page);
        b.raw(0x30);
        for (unsigned part = 0; part < 5; part++)
        {
            unsigned n = part == 4 ? 64 : 512;
            b.data(n);
            bytes.insert(bytes.end(), b.buf, b.buf + n);
        }
    }
    return bytes;
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    unsigned id = std::stoul(argv[2], nullptr, 0);
    unsigned erase = id & 0x20000000 ? 0x40000 : 0x20000;
    std::ifstream input(argv[3], std::ios::binary | std::ios::ate);
    assert(input && input.tellg() >= 512 && input.tellg() <= 6 * chunk);
    std::vector<Byte> rom(6 * chunk, 255), old(6 * chunk, 0x55), table(chunk);
    auto size = input.tellg();
    input.seekg(0);
    assert(input.read((char *)rom.data(), size));
    unsetenv("MELONDS_NCARD_FAIL_PROGRAM");
    unsetenv("MELONDS_NCARD_FAIL_ERASE");
    unsetenv("MELONDS_NCARD_WEAR_LIMIT");
    setenv("MELONDS_NCARD_TIMING", "0,100,200", 1);
    Bus b;
    const udisk_update_io io{&b, program, sum};
    auto install = [&](const std::vector<Byte> &data)
    {
        ordinal = 0;
        assert(udisk_install_payload(data.data(), data.size(), erase, table.data(), &io) ==
               UDISK_UPDATE_OK);
    };
    b.dev = NCard::Open(argv[1], id);
    assert(b.dev);
    install(rom);
    const unsigned steps = ordinal;
    assert(steps == 448 + (erase == 0x40000 ? 4 : 7));
    auto golden = window(b);
    for (const char *prefix : {"0", "1", "50", "99"})
    {
        setenv("MELONDS_NCARD_CUT_PERCENT", prefix, 1);
        for (unsigned step = 1; step <= steps; step++)
        {
            b.dev = NCard::Open(argv[1], id);
            assert(b.dev);
            stopAt = 0;
            install(old);
            stopAt = step;
            try
            {
                install(rom);
                return 1;
            }
            catch (const PowerLoss &)
            {
                assert(ordinal == step);
            }
            stopAt = 0;
            install(rom);
            b.dev->Reset();
            if (window(b) != golden || b.dev->Unknown)
            {
                std::fprintf(stderr, "Mismatch: %u-byte erase, cut %u, prefix %s\n", erase, step,
                             prefix);
                return 1;
            }
        }
        std::printf("PASS %u/%u reinstall checks, %u pages/block, interrupted prefix %s%%\n", steps,
                    steps, erase / 2048, prefix);
        std::fflush(stdout);
    }
}
