// SPDX-License-Identifier: GPL-3.0-or-later
static void mediaChecks(const char *base, unsigned id, const std::string &journal)
{
    unsigned block = id & 0x20000000 ? 128 : 64;
    const unsigned first = 0x300000 / 2048;
    setenv("MELONDS_NCARD_BAD_BLOCK", "999999", 1);
    assert(!NCard::Open(base, id));
    setenv("MELONDS_NCARD_BAD_BLOCK", std::to_string(first / block).c_str(), 1);
    setenv("MELONDS_NCARD_WEAK_PAGE", std::to_string(first + block).c_str(), 1);
    Bus b{NCard::Open(base, id, journal.c_str())};
    assert(b.dev);
    auto reject = [&]() {
        b.erase(first + block - 1);
        b.raw(0x70);
        b.data(4);
        assert(b.buf[0] == 0xc1 && !b.dev->Wear(first));
        b.raw(0x80);
        b.select(first);
        b.cmd(0xd1, 0x44, 0);
        b.raw(0x10);
        b.raw(0x70);
        b.data(4);
        assert(b.buf[0] == 0xc1);
        assert(b.dev->Read(first * 2048, b.buf, 1) && b.buf[0] == 255);
    };
    reject();
    b.erase(first + block);
    b.program(first + block, 0xaa);
    b.program(first + block + 1, 0xaa);
    b.dev.reset();
    b.dev = NCard::Open(base, id, journal.c_str());
    assert(b.dev);
    assert(b.dev->Read((first + block) * 2048, b.buf, 2) && b.buf[0] == 0xab && b.buf[1] == 0xab);
    assert(b.dev->Read((first + block + 1) * 2048, b.buf, 1) && b.buf[0] == 0xaa);
    reject();
    unsetenv("MELONDS_NCARD_BAD_BLOCK");
    unsetenv("MELONDS_NCARD_WEAK_PAGE");
    auto restored = b.dev->Restore(b.dev->Snapshot());
    assert(restored);
    b.dev = std::move(restored);
    reject();
    puts("PASS bad block and silent bit failure, adjacent data, reopen and checkpoint");
}
