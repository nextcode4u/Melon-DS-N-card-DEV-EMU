// SPDX-License-Identifier: GPL-3.0-or-later
#include "bus.h"
#include "timing.inc"
#include "interruption.inc"
#include "lifecycle.inc"
#include "media.inc"
static void bootChecks(const char *base, unsigned id)
{
    Bus b{NCard::Open(base, id)};
    assert(b.dev);
    Byte header[8] = {}, read[8] = {0xb7}, raw[8] = {0xd2, 0, 0, 0x80, 0};
    assert(!b.dev->Start(header, b.buf, 512));
    assert(!memcmp(b.buf, "DSGBA PA", 8));
    unsigned board;
    memcpy(&board, b.buf + 8, 4);
    assert(board == ((id & 0x20000000) ? 0x10830000 : 0x10430000));
    assert(!b.dev->Start(raw, b.buf, 4));
    assert(!memcmp(b.buf, "\0\0\x08\0", 4));
    b.control(board);
    assert(b.dev->Start(read, b.buf, 4) == -1);
    auto setup = [&]()
    {
        b.cmd(0x66);
        b.control(0x0d210000);
        b.control(0x0fb00000);
        b.control(board);
    };
    b.program(0x80000 / 2048, 31);
    setup();
    assert(!b.dev->Start(read, b.buf, 512) && b.buf[0] == 31);
    assert(!b.dev->InHandoff());
    auto selectSecondary = [&](){
        b.control(0x07000000);
        b.control(0x08040000);
        b.control(0x09000000);
    };
    selectSecondary();
    assert(b.dev->InHandoff());
    setup();
    assert(b.dev->InHandoff());
    b.cmd(0x86);
    assert(!b.dev->InHandoff());
    selectSecondary();
    assert(!b.dev->InHandoff());
    b.dev->Reset();
    setup();
    selectSecondary();
    assert(b.dev->InHandoff());
    auto selectMenu = [&]() {
        b.control(0x07000000);
        b.control(0x08200000);
        b.control(0x09000000);
    };
    selectMenu(); // Stock uDisk hands off to the menu at 0x200000.
    assert(b.dev->InHandoff());
    b.cmd(0x86);
    assert(!b.dev->InHandoff());
    selectMenu(); // Reselecting the same map is not a firmware transition.
    assert(!b.dev->InHandoff());
    b.dev->Reset();
    setup();
    selectSecondary();
    b.dev->Reset();
    assert(!b.dev->InHandoff());
    assert(b.dev->Start(read, b.buf, 512) == -1);
    b.cmd(0x66);
    b.control(0x0d210000);
    b.dev->Reset();
    b.control(0x0fb00000);
    b.control(board);
    assert(b.dev->Start(read, b.buf, 4) == -1);
    setup();
    assert(!b.dev->Start(read, b.buf, 512) && b.buf[0] == 31);
    // Exercise the raw main and spare header windows with nonblank records.
    b.program(0, 40);
    b.program(1, 41);
    Byte window[4096];
    assert(!b.dev->Start(header, window, sizeof window));
    for (int i = 0; i < 8; i++)
    {
        assert(window[0x400 + 128 * i] == 0x67);
        assert(window[0x800 + 128 * i] == 0xff);
        assert(window[0x820 + 128 * i] == 0x6f);
    }
    assert(window[0xc00] == 40);
    header[3] = 0x88;
    assert(!b.dev->Start(header, b.buf, 512) && b.buf[0] == 0x67 && b.buf[64] == 255);
    puts("PASS header mirrors, raw D2, board setup, primary B7 and cold reset");
}
int main(int argc, char **argv)
{
    assert(argc == 4);
    unsigned id = std::stoul(argv[2], nullptr, 0);
    const unsigned block = id & 0x20000000 ? 128 : 64;
    mediaChecks(argv[1],id,std::string(argv[3])+".media");
    lifecycle(argv[1],id,std::string(argv[3])+".wear");
    interruptionChecks(argv[1],id,std::string(argv[3])+".interrupt");
    timingChecks(argv[1], id);
    bootChecks(argv[1], id);
    // Test on a generated cart only. All mutations live in a temporary journal.
    Bus b{NCard::Open(argv[1], id, argv[3])};
    assert(b.dev);
    b.raw(0x90);
    b.cmd(0xd1, 0x51);
    b.data(4);
    assert(!std::memcmp(&id, b.buf, 4));
    const unsigned p = 0x300000 / 2048;
    b.erase(p);
    b.program(p, 45);
    b.raw(0);
    b.select(p, 2048);
    b.raw(0x30);
    b.data(4);
    assert(b.buf[0] == 0x67 && b.buf[3] == 1);
    b.data(4);
    assert(b.buf[0] == 0x68);
    for (unsigned n = 0; n < 4; n++)
    {
        b.raw(5);
        b.cmd(0xd1, 0x52, n * 512);
        b.raw(0xe0);
        b.data(512);
        for (unsigned i = 0; i < 512; i++)
            assert(b.buf[i] == Byte(45 + i + n));
    }
    b.program(p, 255);
    b.dev->Read(p * 2048, b.buf, 2);
    assert(b.buf[0] == 45 && b.buf[1] == 0);
    b.program(p + block, 112);
    b.erase(p + block - 1);
    b.dev->Read(p * 2048, b.buf, 1);
    assert(b.buf[0] == 255);
    b.dev->Read((p + block) * 2048, b.buf, 1);
    assert(b.buf[0] == 112);
    // Two adjacent logical chunks point to different physical regions.
    b.raw(0x80);
    b.select(p);
    b.cmd(0xd1, 0x44, 0x340000);
    b.cmd(0xd1, 0x44, 0x380000);
    b.raw(0x10);
    b.erase(0x340000 / 2048);
    b.erase(0x380000 / 2048);
    b.program(0x340000 / 2048 + 7, 55);
    b.program(0x380000 / 2048, 66);
    b.control(0x07000000);
    b.control(0x08300000);
    b.control(0x09000000);
    Byte rom[8] = {0xb7, 0, 0, 0x3f, 0xfe};
    assert(b.dev->Start(rom, b.buf, 4) == 0);
    assert(b.buf[0] == 56 && b.buf[1] == 57 && b.buf[2] == 66 && b.buf[3] == 67);
    b.control(0x0d000000);
    Byte first[] = {0x87, 8, 0, 0, 0, 0, 23, 0}, rest[] = {0x7e, 0, 24, 0, 0x7e, 0, 25, 0};
    b.dev->Start(first, b.buf, 4);
    assert(b.dev->Start(rest, b.buf, 512) == 1);
    for (int i = 0; i < 125; i++)
    {
        b.buf[4 * i] = 0x7e;
        b.buf[4 * i + 2] = 26 + i;
    }
    b.dev->Finish(rest, b.buf, 512);
    Byte read[] = {0, 8, 0, 0, 0, 0, 0, 0};
    b.dev->Start(read, b.buf, 512);
    for (unsigned i = 0; i < 128; i++)
        assert(b.buf[i * 2] == 23 + i);
    b.dev->Start(first, b.buf, 4);
    std::memset(b.buf, 0, 512);
    b.buf[0] = 0x7e;
    b.dev->Finish(rest, b.buf, 512);
    b.dev->Start(read, b.buf, 512);
    assert(b.buf[6] == 0 && b.buf[8] == 27);
    b.control(0x0d210000);
    b.control(0x0c200000);
    b.spi({6});
    b.spi({2, 0, 8, 72});
    assert(b.spi({3, 0, 8, 0}) == 72);
    b.dev.reset();
    b.dev = NCard::Open(argv[1], id, argv[3]);
    assert(b.dev);
    b.control(0x0c200000);
    assert(b.spi({3, 0, 8, 0}) == 72);
    b.control(0x0c000000);
    b.spi({6});
    b.spi({0x0a, 4, 0x33});
    assert(b.spi({0x0b, 4, 0}) == 0x33);
    b.control(0x0c330000);
    b.spi({6});
    b.spi({0x0a, 1, 2, 3, 0x55});
    assert(b.spi({0x0b, 1, 2, 3, 0, 0}) == 0x55);
    b.spi({6});
    b.spi({0x20, 1, 2, 3});
    assert(b.spi({3, 1, 2, 3, 0}) == 0xff);
    assert(!b.dev->Read(0xffffffff, b.buf, 512));
    b.dev->Read(0x380000, b.buf, 1);
    assert(b.buf[0] == 66);
    b.dev.reset();
    std::ofstream(argv[3], std::ios::binary | std::ios::app).put('x');
    assert(!NCard::Open(argv[1], id, argv[3]));
    setenv("MELONDS_NCARD_FAIL_PROGRAM", "1", 1);
    setenv("MELONDS_NCARD_FAIL_ERASE", "1", 1);
    b.dev = NCard::Open(argv[1], id);
    assert(b.dev);
    b.raw(0x80);
    b.select(p);
    b.cmd(0xd1, 0x44, 0x12345678);
    b.raw(0x10);
    b.raw(0x70);
    b.data(4);
    assert(b.buf[0] == 0xc1 && b.dev->Programs == 0);
    b.dev->Read(p * 2048, b.buf, 4);
    assert(b.buf[0] == 255);
    b.program(p, 23);
    b.erase(p);
    b.raw(0x70);
    b.data(4);
    assert(b.buf[0] == 0xc1 && b.dev->Erases == 0);
    b.dev->Read(p * 2048, b.buf, 1);
    assert(b.buf[0] == 23);
    b.erase(p);
    assert(b.dev->Erases == 1);
    puts("PASS injected erase and program faults, status latch, retries and SPI regions");
    puts("PASS NAND ID, D3 packing, OOB, 1-to-0, erase bounds, B7 mapping, SRAM, SPI, restart and torn "
         "overlay");
}
