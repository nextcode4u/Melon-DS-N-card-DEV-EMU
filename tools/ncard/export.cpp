// Extract a synthetic volume using the emulated NAND after replaying the
// overlay. For testing only: expects the generator's block table.
#include "../../src/NCard.h"
#include "output.h"
#ifdef NDEBUG
#error This test utility requires assertions enabled
#endif
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <array>
using melonDS::NDSCart::NCard;
using Byte = uint8_t;
int main(int argc, char **argv)
{
    assert(argc == 5);
    unsigned id = std::strtoul(argv[2], nullptr, 0);
    auto dev = NCard::Open(argv[1], id, argv[3]);
    if (!dev)
        return 1;
    auto out = new_output(argv[4]);
    if (!out)
        return 2;
    const unsigned pages = (id & 0x20000000) ? 128 : 64, erase = pages * 2048;
    std::array<Byte, 65536> table;
    assert(dev->Read(64 * erase - 1048576, table.data(), table.size()));
    auto entry = [&](unsigned i) { return ((unsigned(table[2 * i]) << 8) + table[2 * i + 1]) << 16; };
    const unsigned blocks = (entry(32767) / erase - 64) / 64 * 64;
    assert(blocks && blocks < 16384 && !(blocks % 64));
    std::array<bool, 16384> used{};
    for (unsigned i = 0; i < blocks; i++)
    {
        unsigned slot = entry(i) / erase;
        assert(entry(i) % erase == 0 && slot >= 64 && slot < used.size() && !used[slot]);
        used[slot] = true;
    }
    auto marker = [&](unsigned row)
    {
        Byte cmd[8] = {0xd1, 0x61, 0}, buf[64] = {};
        dev->Start(cmd, buf, 4);
        cmd[1] = 0x55;
        cmd[3] = 8;
        cmd[4] = row;
        cmd[5] = row >> 8;
        cmd[6] = row >> 16;
        dev->Start(cmd, buf, 4);
        cmd[1] = 0x61;
        cmd[2] = 0x30;
        dev->Start(cmd, buf, 4);
        cmd[0] = 0xd0;
        dev->Start(cmd, buf, 64);
        assert(buf[7] == buf[11] && buf[7] == buf[15]);
        return unsigned(buf[7]);
    };
    for (unsigned zone = 0; zone < blocks / 64; ++zone)
    {
        std::array<unsigned, 62> main = {}, pending = {}, cut = {};
        for (unsigned b = 0; b < 64; b++)
        {
            unsigned row = entry(64 * zone + b) / 2048;
            auto key = marker(row);
            if (key == 255)
                continue;
            assert(key < 62);
            if (marker(row + pages - 1) == key)
            {
                assert(!main[key]);
                main[key] = row;
            }
            else
            {
                assert(!pending[key]);
                pending[key] = row;
                while (cut[key] < pages && marker(row + cut[key]) == key)
                    ++cut[key];
            }
        }
        for (unsigned block = 0; block < 62; block++)
        {
            for (unsigned i = 0; i < pages; i++)
            {
                if ((zone * 62 + block) * pages + i < 62 * pages / 4)
                    continue;
                unsigned row = i < cut[block] ? pending[block] : main[block];
                Byte page[2048];
                if (row)
                    assert(dev->Read((row + i) * 2048, page, sizeof page));
                else
                    std::memset(page, 255, sizeof page);
                assert(std::fwrite(page, 1, sizeof page, out) == sizeof page);
            }
        }
    }
    assert(!std::fclose(out));
    std::string s = std::string(argv[4]) + ".sram";
    auto ram = new_output(s.c_str());
    if (!ram)
        return 2;
    Byte cmd[8] = {0xc1, 0x0d}, buf[512];
    dev->Start(cmd, buf, 4);
    cmd[0] = 0;
    cmd[1] = 8;
    for (unsigned addr = 0; addr < 2 * NCard::Save; addr += 512)
    {
        cmd[2] = addr >> 16;
        cmd[3] = addr >> 8;
        dev->Start(cmd, buf, 512);
        for (unsigned i = 0; i < 512; i += 2)
            assert(std::fputc(buf[i], ram) != EOF);
    }
    assert(!std::fclose(ram));
    return 0;
}
