// Power-loss model: the previous complete page survives until ready.
// Use a journal separate from the command tests.
static void interruptionChecks(const char* base, unsigned id, const std::string& journal)
{
    setenv("MELONDS_NCARD_TIMING","30,100,200",1);
    Bus b{NCard::Open(base,id,journal.c_str())};
    assert(b.dev);
    auto reopen = [&]() {
        b.dev.reset();
        b.dev = NCard::Open(base,id,journal.c_str());
        assert(b.dev);
    };
    const unsigned page=0x300000 / 2048;
    auto read = [&]() {
        assert(b.dev->Read(page*2048,b.buf,1));
        return b.buf[0];
    };
    auto timed = [&](Byte code,unsigned t) {
        Byte c[8]={0xd1,0x61,code};
        assert(b.dev->StartTimed(c,b.buf,4,t,0xa7000000)==0);
    };
    auto program = [&](unsigned t) {
        b.raw(0x80); b.select(page);
        b.cmd(0xd1,0x44,0x12345678);
        timed(0x10,t);
    };
    auto erase = [&](unsigned t) {
        b.raw(0x60); b.cmd(0xd1,0x53,page+1);
        timed(0xd0,t);
    };
    assert(read()==255);
    program(0); b.dev->Advance(139);
    assert(read()==255 && b.dev->Programs==0);
    b.dev->Reset(); b.dev->Advance(1000);
    assert(read()==255);
    program(1000);
    timed(0xff,1099);
    b.dev->Advance(2000);
    assert(read()==255);
    program(2000); reopen();
    assert(read()==255);
    program(0); b.dev->Advance(140); b.dev->Advance(141);
    assert(read()==0x78 && b.dev->Programs==1);
    reopen();
    erase(0); b.dev->Advance(239);
    assert(read()==0x78 && b.dev->Erases==0);
    reopen();
    assert(read()==0x78);
    erase(0);
    Byte poll[8]={0xc2};
    b.dev->StartTimed(poll,b.buf,4,199,0xa7000000);
    assert(b.buf[0]==0 && read()==0x78);
    b.dev->StartTimed(poll,b.buf,4,200,0xa7000000);
    assert(b.buf[0]==128 && read()==255 && b.dev->Erases==1);
    reopen();
    assert(read()==255);
    // The read gap can cross the deadline before status is sampled.
    program(0);
    Byte status[8]={0xd0};
    b.dev->StartTimed(status,b.buf,4,95,0xa7000001);
    assert(b.buf[0]==192 && read()==0x78 && b.dev->EarlyCommands==0);
    erase(300); timed(0xff,500);
    reopen();
    assert(read()==255);
    unsetenv("MELONDS_NCARD_TIMING");
    puts("PASS timed visibility, no-poll completion, gap crossing, reset and reopen before/at deadline");
}
