// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic unprogrammed test pages. No ROM or dump required.
#include "bus.h"
#include <algorithm>
#include <cstdlib>

static void check(const char* path, unsigned id, unsigned ticks)
{
    Bus bus{NCard::Open(path, id)};
    assert(bus.dev);
    Byte read[] = {0xd1, 0x61, 0x30, 0, 0, 0, 0, 0};
    Byte poll[8] = {0xc2};
    for (unsigned control : {0xa7000000u, 0xaf000000u})
    {
        bus.dev->Reset();
        bus.raw(0);
        bus.select(1);
        bus.dev->StartTimed(read, bus.buf, 4, 500, control);
        if (ticks)
        {
            bus.dev->StartTimed(poll, bus.buf, 4, 500 + ticks - 1, control);
            assert(bus.buf[0] == 0);
        }
        bus.dev->StartTimed(poll, bus.buf, 4, 500 + ticks, control);
        assert(bus.buf[0] == 128);
    }
}
static void readFault(const char *path)
{
    for (auto bad : {"1:1", "1:1:0", "1:1:2:", "1048576:0:1", "0:16384:1", "-1:3:1"}) {
        setenv("MELONDS_NCARD_READ_FAULT",bad,1);
        assert(!NCard::Open(path,0x2555d5ec));
    }
    setenv("MELONDS_NCARD_READ_FAULT","3024:8656:2",1);
    Bus bus{NCard::Open(path,0x2555d5ec)};
    assert(bus.dev);
    for (int run=0;run<2;++run) {
        bus.dev->Reset();
        unsigned index=0;
        for (unsigned page : {3024,3025,3024,3024}) {
            bus.raw(0);
            bus.select(page,1076);
            bus.raw(0x30);
            bus.data(4);
            assert(!bus.buf[2]);
            bus.data(4);
            assert(bus.buf[2] == (index++ == 2));
            Byte clean=255;
            assert(bus.dev->Read(page*2048+1082,&clean,1) && clean==0);
        }
    }
    // Sampling too early must neither consume the fault nor advance the column.
    setenv("MELONDS_NCARD_TIMING","600/900,0,0",1);
    setenv("MELONDS_NCARD_READ_FAULT","3024:8656:1",1);
    Bus timed{NCard::Open(path,0x2555d5ec)};
    assert(timed.dev);
    for (unsigned slow : {0u,1u}) {
        unsigned control=0xa7000000 | (slow<<27);
        Byte read[8]={0xd1,0x61,0x30}, data[8]={0xd0};
        timed.dev->Reset();
        timed.raw(0);
        timed.select(3024,1080);
        timed.dev->StartTimed(read,timed.buf,4,100,control);
        unsigned ready=700+300*slow;
        timed.dev->StartTimed(data,timed.buf,4,ready-1,control);
        assert(timed.buf[2]==255);
        timed.dev->StartTimed(data,timed.buf,4,ready,control);
        assert(timed.buf[2]==1);
    }
    unsetenv("MELONDS_NCARD_TIMING");
    unsetenv("MELONDS_NCARD_READ_FAULT");
    puts("PASS transient bit errors, split transfers, reset and clean backing reads");
}

static void spread(const char *path)
{
    setenv("MELONDS_NCARD_TIMING","600:900:1200/1500:1800:2100,0,0",1);
    Bus bus{NCard::Open(path,0x2555d5ec)};
    assert(bus.dev);
    Byte read[8]={0xd1,0x61,0x30}, poll[8]={0xc2};
    for(unsigned cycle=0;cycle<2;++cycle) {
        bus.dev->Reset();
        unsigned buckets[2][3]={};
        for(unsigned i=0;i<101;++i) {
            for(unsigned slow=0;slow<2;++slow) {
                unsigned control=0xa7000000 | (slow<<27);
                unsigned start=(i*2+slow)*3000;
                bus.raw(0);
                bus.select(1);
                bus.dev->StartTimed(read,bus.buf,4,start,control);
                unsigned tick=600+900*slow;
                while(tick<=1200+900*slow){
                    bus.dev->StartTimed(poll,bus.buf,4,start+tick,control);
                    if(bus.buf[0]==128)break;
                    ++tick;
                }
                assert(tick<=1200+900*slow);
                if(i==0) assert(tick==900+900*slow);
                if(tick==600+900*slow)++buckets[slow][0];
                if(tick<=900+900*slow)++buckets[slow][1];
                if(tick==1200+900*slow)++buckets[slow][2];
            }
        }
        for(auto& b:buckets) assert(b[0]==11 && b[1]==51 && b[2]==11);
    }
    for(auto bad:{"9:8:10,1,1","100/0,5:9,1","1/2,3,4:5:6:7","1/,3,4","1,2,3x"}) {
        setenv("MELONDS_NCARD_TIMING",bad,1);
        assert(!NCard::Open(path,0x2555d5ec));
    }
    unsetenv("MELONDS_NCARD_TIMING");
    puts("PASS independent fast/slow timing bands, percentiles, repeatable reset and malformed settings");
}

static void writes(const char* path, unsigned id, bool calibrated)
{
    Bus bus{NCard::Open(path, id)};
    assert(bus.dev);
    const unsigned row=0x400000/2048;
    for (bool erase : {false, true}) {
        unsigned delays[101];
        for (unsigned i=0;i<101;++i) {
            unsigned t=i*60000+(erase?7000000:0);
            if (erase) {
                bus.raw(0x60);
                bus.cmd(0xd1,0x53,row);
            } else {
                bus.raw(0x80);
                bus.select(row+i);
            }
            Byte confirm[8]={0xd1,0x61,Byte(erase?0xd0:0x10)}, poll[8]={0xc2};
            bus.dev->StartTimed(confirm,bus.buf,4,t,0xa7000000);
            unsigned dt=0;
            for (;;) {
                bus.dev->StartTimed(poll,bus.buf,4,t+dt,0xa7000000);
                if(bus.buf[0]==0x80) break;
                assert(++dt<=41000 && bus.buf[0]==0);
            }
            delays[i]=dt;
        }
        std::sort(delays,delays+101);
        if(!calibrated) assert(delays[100]==0);
        else if(erase) assert(delays[10]==5466 && delays[50]==40616 && delays[90]==40618);
        else assert(delays[10]==6090 && delays[50]==14202 && delays[90]==40098);
    }
    assert(bus.dev->Programs==101 && bus.dev->Erases==101 && !bus.dev->EarlyCommands);
}
static void mapProbe(const char *path, unsigned id, bool linear)
{
    Bus bus{NCard::Open(path,id)};
    assert(bus.dev);
    Byte page[2048], spare[64];
    memset(spare,255,sizeof spare);
    for(unsigned at : {0x300000u,0x800000u}) bus.erase(at/2048);
    for(unsigned i=0;i<3;i++) {
        unsigned slot=0x300000+(i==1?0x4000:i*0x10000);
        unsigned target=0x800000+i*0x4000;
        memset(page,255,sizeof page);
        for(unsigned j=0;j<4;j++) page[8+j]=Byte(target>>(8*j));
        bus.programRecord(slot/2048,page,spare);
        memset(page,0x41+i,sizeof page);
        bus.programRecord(target/2048,page,spare);
    }
    // Distinct sentinels for entries 16382 and 16383 of each half.
    for(unsigned bank=0;bank<2;bank++) {
        memset(page,255,sizeof page);
        for(unsigned j=0;j<2;j++) {
            unsigned target=0x810000+(bank*2+j)*0x4000;
            for(unsigned k=0;k<4;k++) page[2040+4*j+k]=Byte(target>>(8*k));
        }
        bus.programRecord((0x300000+bank*0x20000+0xf800)/2048,page,spare);
        for(unsigned j=0;j<2;j++) {
            memset(page,0x51+bank*2+j,sizeof page);
            bus.programRecord((0x810000+(bank*2+j)*0x4000)/2048,page,spare);
        }
    }
    auto read=[&](unsigned slot,unsigned expected,unsigned address=0x8000) {
        for(unsigned value:{0x07000000u,0x08000000u|slot,0x09000000u,0x0fb40000u})
            bus.control(value);
        Byte cmd[8]={0xb7,Byte(address>>24),Byte(address>>16),Byte(address>>8),Byte(address)};
        assert(bus.dev->Start(cmd,bus.buf,512)==0);
        for(Byte v:bus.buf) assert(v==expected);
    };
    read(0x300000,0x41);
    for(unsigned delta:{4,32,256,2048,4096,8192,16384})
        read(0x300000+delta,delta==16384 && !linear?0x42:0x41);
    for(unsigned i=0;i<32;i++) {
        for(unsigned j=0;j<2;j++) {
            read(0x320000,0x53+j,0xfff8000+j*0x4000);
            read(0x300000,0x51+j,0xfff8000+j*0x4000);
        }
        read(0x320000,0x43);
        read(0x300000,0x41);
    }
    assert(bus.dev->Unknown==0);
    if (linear) {
        // The same table entry at 300008 is reached from three bases.
        read(0x2f0000,0x41,0x10008000);
        read(0x2e0000,0x41,0x20008000);
        // Use distinct data at both ends of NAND and a nonzero suboffset.
        for (unsigned base : {0u,0x7fffc000u}) {
            bus.erase(base/2048);
            memset(page,base?0xb2:0xa1,sizeof page);
            bus.programRecord((base+0x1000)/2048,page,spare);
        }
        bus.erase(0x380000/2048);
        read(0x360000,0xb2,0x20001000);
        memset(page,0,sizeof page);
        bus.programRecord(0x380000/2048,page,spare);
        read(0x360000,0xa1,0x20001000);
        puts("PASS DS-Linker linear B7 lookup, erased and zero entries");
    } else {
        read(0x2e0000,0xff,0x20008000);
        assert(bus.dev->Unknown==1);
    }
    puts("PASS seven MapProbe9 aliases, four high entries, chip isolation and shared-block alternating reads");
}

int main(int argc, char** argv)
{
    assert(argc == 3);
    unsetenv("MELONDS_NCARD_MODEL");
    mapProbe(argv[1],0x2555d5ec,true);
    mapProbe(argv[1],0xa555d5ec,false);
    setenv("MELONDS_NCARD_MODEL","linker",1);
    mapProbe(argv[1],0xa555d5ec,true);
    setenv("MELONDS_NCARD_MODEL","generic",1);
    mapProbe(argv[1],0x2555d5ec,false);
    setenv("MELONDS_NCARD_MODEL","sunny",1);
    check(argv[1],0x2555d5ec,2011);
    setenv("MELONDS_NCARD_MODEL","invalid",1);
    assert(!NCard::Open(argv[1],0x2555d5ec));
    unsetenv("MELONDS_NCARD_MODEL");
    puts("PASS explicit controller profiles independent of NAND identity");
    readFault(argv[1]);
    spread(argv[1]);
    // Query all 101 positions on each clock, then check the quantiles.
    Bus measured{NCard::Open(argv[1],0x2555d5ec)};
    assert(measured.dev);
    for (unsigned slow=0; slow<=1; ++slow) {
        unsigned values[101];
        for(unsigned i=0;i<101;i++) {
            unsigned t=3000*i+slow*400000, ctrl=0xa7000000|(slow<<27);
            measured.raw(0); measured.select(1);
            Byte op[8]={0xd1,0x61,0x30}, poll[8]={0xc2};
            measured.dev->StartTimed(op,measured.buf,4,t,ctrl);
            unsigned dt=0;
            do {
                assert(++dt<2000);
                measured.dev->StartTimed(poll,measured.buf,4,t+dt,ctrl);
            } while(!measured.buf[0]);
            values[i]=dt;
        }
        std::sort(values,values+101);
        assert(values[10]==(slow?517:578) && values[50]==(slow?1101:994) &&
               values[90]==(slow?1539:1514));
    }
    writes(argv[1],0x2555d5ec,true);
    writes(argv[1],0xa555d5ec,false);
    puts("PASS Suite 10 program and erase percentiles, chip isolation and busy polling");
    check(argv[1], 0xa555d5ec, 0);
    check(argv[2], 0x2514d3ec, 2011);
    setenv("MELONDS_NCARD_TIMING", "off", 1);
    check(argv[1], 0x2555d5ec, 0);
    writes(argv[1],0x2555d5ec,false);
    setenv("MELONDS_NCARD_TIMING", "950,0,0", 1);
    check(argv[1], 0x2555d5ec, 950);
    puts("PASS 2555D5EC read threshold on both clocks, chip isolation, Sunny Flash and overrides");
}
