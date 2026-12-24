// Hardware-facing calls should observe busy until the emulated deadline.
// No real-time sleeps or physical device accesses.
static void timingChecks(const char* base, unsigned id)
{
    const char* env=std::getenv("MELONDS_NCARD_TIMING");
    std::string saved=env?env:"";
    setenv("MELONDS_NCARD_TIMING","123,456,789",1);
    Bus b{NCard::Open(base,id)};
    assert(b.dev);
    Byte poll[8]={0xc2},status[8]={0xd0},confirm[8]={0xd1,0x61,0x30};
    auto run=[&](Byte* cmd,uint64_t cycle,unsigned control=0){
        assert(!b.dev->StartTimed(cmd,b.buf,4,cycle,control));
        return b.buf[0];
    };
    const unsigned row=0x300000/2048;
    b.raw(0);b.select(row);
    run(confirm,100);
    assert(run(poll,222)==0);
    assert(run(poll,223)==0x80);
    b.raw(0x80); b.select(row);
    confirm[2]=0x10;
    run(confirm,300);
    assert(run(status,420)==0x80);
    assert(run(poll,755)==0);
    assert(run(status,756)==0xc0);
    b.raw(0x60); b.cmd(0xd1,0x53,row);
    confirm[2]=0xd0;
    run(confirm,1000,1u<<27);
    assert(run(poll,1812)==0);
    assert(run(poll,1813)==0x80);
    b.raw(0);b.select(row);confirm[2]=0x30;
    run(confirm,2000);
    assert(run(poll,2100,5)==0x80);
    b.raw(0);b.select(row);run(confirm,2300);
    b.dev->Reset();
    assert(run(poll,0)==0x80);
    assert(b.dev->BusyPolls==4 && !b.dev->EarlyCommands);
    setenv("MELONDS_NCARD_TIMING","123,-1,0",1);
    assert(!NCard::Open(base,id));
    setenv("MELONDS_NCARD_TIMING","off",1);
    Bus fast{NCard::Open(base,id)};
    fast.raw(0);fast.select(row);
    fast.dev->StartTimed(confirm,fast.buf,4,100,0);
    fast.dev->StartTimed(poll,fast.buf,4,101,0);
    assert(fast.buf[0]==128);
    if(!saved.empty()) setenv("MELONDS_NCARD_TIMING",saved.c_str(),1);
    else unsetenv("MELONDS_NCARD_TIMING");
    puts("PASS read, program, erase timing boundaries, status, reset, clock divider and gaps");
}
