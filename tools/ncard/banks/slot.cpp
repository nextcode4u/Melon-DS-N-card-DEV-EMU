// SPDX-License-Identifier: GPL-3.0-or-later
// Bridge nrioTool's host recovery routines to a disposable virtual device.
#include "../bus.h"
static Bus bus;
static const char *base, *journal;
static unsigned id;
extern "C" void reopen_cart()
{
    bus.dev.reset();
    bus.dev = NCard::Open(base, id, journal);
    assert(bus.dev);
}
extern "C" unsigned open_cart(const char *image, const char *overlay, const char *chip)
{
    base = image;
    journal = overlay;
    id = std::stoul(chip, nullptr, 0);
    reopen_cart();
    return (id & 0x20000000) ? 128 : 64;
}
extern "C" bool read_page(unsigned addr, Byte *data, Byte *spare)
{
    assert(!(addr % 2048));
    bus.raw(0);
    bus.select(addr / 2048);
    bus.raw(0x30);
    for (unsigned i = 0; i < 2048; i += 512)
    {
        bus.data(512);
        memcpy(data + i, bus.buf, 512);
    }
    bus.data(64);
    memcpy(spare, bus.buf, 64);
    return bus.dev->Unknown == 0;
}
static bool status()
{
    bus.raw(0x70);
    bus.data(4);
    return bus.buf[0] == 0xc0 && !bus.dev->Unknown;
}
extern "C" bool erase_block(unsigned at)
{
    assert(at >= 0x400000 && at < 0x4c0000 && !(at % ((id & 0x20000000) ? 0x40000 : 0x20000)));
    bus.erase(at / 2048);
    return status();
}
extern "C" bool program_page(unsigned addr, const Byte *data, const Byte *spare)
{
    assert(addr >= 0x400000 && addr < 0x4c0000 && !(addr % 2048));
    bus.raw(0x80);
    bus.select(addr / 2048);
    for (unsigned i = 0; i < 2048; i += 512)
    {
        Byte cmd[8] = {0xd3};
        cmd[7] = data[i];
        memcpy(bus.buf, data + i + 1, 511);
        bus.buf[511] = 255;
        assert(bus.dev->Start(cmd, bus.buf, 512) == 1);
        bus.dev->Finish(cmd, bus.buf, 512);
    }
    for (unsigned i = 0; i < 64; i += 4)
    {
        uint32_t word;
        memcpy(&word, spare + i, 4);
        bus.cmd(0xd1, 0x44, word);
    }
    bus.raw(0x10);
    return status();
}
