// Exercise virtual power cuts, persistent wear and independently reopenable forks.
static void lifecycle(const char *base, unsigned id, const std::string &path)
{
    setenv("MELONDS_NCARD_CUT_PERCENT", "50", 1);
    setenv("MELONDS_NCARD_WEAR_LIMIT", "1", 1);
    setenv("MELONDS_NCARD_TIMING", "0,100,200", 1);
    Bus b{NCard::Open(base, id, path.c_str())};
    assert(b.dev);
    const unsigned first = 0x300000 / 2048;
    const unsigned count = (id & 0x20000000) ? 128 : 64;
    auto read = [&](unsigned row)
    {
        assert(b.dev->Read(row * 2048, b.buf, 1));
        return b.buf[0];
    };
    Byte confirm[8] = {0xd1, 0x61, 0x10};
    b.raw(0x80);
    b.select(first);
    b.cmd(0xd1, 0x44, 0x11223344);
    b.select(first, 1024);
    b.cmd(0xd1, 0x44, 0x55667788);
    b.dev->StartTimed(confirm, b.buf, 4, 0, 0xa7000000);
    auto pending = b.dev->Snapshot();
    assert(!pending.empty() && read(first) == 255);
    b.dev->Reset();
    assert(read(first) == 0x44);
    assert(b.dev->Read(first * 2048 + 1024, b.buf, 1) && b.buf[0] == 255);
    b.program(first + count - 1, 0x16);
    b.raw(0x60);
    b.cmd(0xd1, 0x53, first);
    confirm[2] = 0xd0;
    b.dev->StartTimed(confirm, b.buf, 4, 0, 0xa7000000);
    b.dev.reset();
    b.dev = NCard::Open(base, id, path.c_str());
    assert(b.dev && read(first) == 255 && read(first + count - 1) == 0x16);
    assert(b.dev->Wear(first) == 0);
    b.erase(first);
    b.program(first, 0x58);
    b.dev.reset();
    b.dev = NCard::Open(base, id, path.c_str());
    assert(b.dev && b.dev->Wear(first) == 1);
    b.erase(first);
    b.raw(0x70);
    b.data(4);
    assert(b.buf[0] == 0xc1 && read(first) == 0x58);
    b.erase(first + count);
    assert(b.dev->Wear(first + count) == 1);
    b.spi({6});
    b.spi({2, 0, 0, 3, 0x56});
    b.control(0x0d000000);
    auto checkpoint = b.dev->Snapshot();
    auto bad = checkpoint;
    bad[50] ^= 1;
    assert(!b.dev->Restore(bad));
    bad.resize(9);
    assert(!b.dev->Restore(bad) && read(first) == 0x58);
    auto restored = b.dev->Restore(pending);
    assert(restored);
    b.dev = std::move(restored);
    const auto fork = b.dev->Branch();
    assert(fork != path && read(first) == 255);
    b.dev->Advance(139);
    assert(read(first) == 255);
    b.dev->Advance(140);
    assert(read(first) == 0x44);
    assert(b.dev->Read(first * 2048 + 1024, b.buf, 1) && b.buf[0] == 0x88);
    restored = b.dev->Restore(checkpoint);
    assert(restored);
    b.dev = std::move(restored);
    auto second = b.dev->Branch();
    assert(second != fork && read(first) == 0x58 && b.dev->Wear(first) == 1);
    assert(b.spi({3, 0, 0, 3, 0}) == 0x56);
    b.dev.reset();
    for (auto p : {path, fork, second})
    {
        b.dev = NCard::Open(base, id, p.c_str());
        assert(b.dev && read(first) == (p == fork ? 0x44 : 0x58));
        assert(b.dev->Wear(first) == (p == fork ? 0u : 1u));
        assert(b.spi({3, 0, 0, 3, 0}) == (p == fork ? 255 : 0x56));
    }
    unsetenv("MELONDS_NCARD_CUT_PERCENT");
    unsetenv("MELONDS_NCARD_WEAR_LIMIT");
    unsetenv("MELONDS_NCARD_TIMING");
    puts("PASS interrupted page and block, persistent wear, pending checkpoint, SRAM, corrupt state and "
         "fork isolation");
}
