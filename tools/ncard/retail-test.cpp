// SPDX-License-Identifier: GPL-3.0-or-later
// Only synthetic pages and fresh disposable journals.
#include "bus.h"
#include <string>
#include <vector>
using Bytes=std::vector<Byte>;
static void word(Byte *p,unsigned n) { for(unsigned i=0;i<4;i++)p[i]=Byte(n>>(8*i)); }
static void trial(const char* base,const char* log,const char* code,unsigned size,unsigned index)
{
    auto name=std::string(log)+code;
    const unsigned id=0x1514f1ec, slot=0x300000, at=0x800000;
    Bus bus{NCard::Open(base,id,name.c_str())};
    assert(bus.dev && size==NCard::RetailSize(code));
    unsigned block=index==6?0x80000:0x20000;
    unsigned exponent=index==4?8:index==5?9:10;
    unsigned start=(0x20000u<<exponent)-0x600000-size;
    Byte page[2048]{},spare[64]{};
    bus.erase(slot/2048); bus.erase(at/2048);
    word(page,at);
    bus.programRecord(slot/2048,page,spare);
    memset(page,0,sizeof page);
    memcpy(page+12,code,4);
    page[18]=index==6?3:0;
    page[20]=exponent;
    word(page+150,start/block);
    bus.programRecord(at/2048,page,spare);
    auto select=[&] {
        bus.control(0x07000000);bus.control(0x08000000|slot);
        bus.control(0x09000000);bus.control(0x0fb40000);
    };
    auto cmd=[&](Byte op,unsigned address,unsigned n=4) {
        Byte c[8]={op,Byte(address>>24),Byte(address>>16),Byte(address>>8),Byte(address)};
        memset(bus.buf,0,sizeof bus.buf);
        int ret=bus.dev->Start(c,bus.buf,n);
        assert(ret==0);
    };
    auto read=[&](unsigned addr,Byte want) {
        cmd(0xb7,addr,512);
        for(Byte v:bus.buf)assert(v==want);
    };
    auto write=[&](unsigned addr,Byte value) {
        Byte c[8]={0x81,Byte(addr>>24),Byte(addr>>16),Byte(addr>>8),Byte(addr)};
        assert(bus.dev->Start(c,bus.buf,512)==1);
        memset(bus.buf,value,512);
        bus.dev->Finish(c,bus.buf,512);
    };
    select();
    cmd(0xb8,0);
    assert(bus.buf[3]==(index==6?0x48:8));
    cmd(0x94,0,48);assert(bus.buf[0]==0xec);
    cmd(0xb2,start);cmd(0xd6,0);assert(bus.buf[0]==0x20);
    read(start,255);
    write(start,3);cmd(0x82,0);read(start,255);
    cmd(0x85,0);write(start,4);cmd(0x84,0);cmd(0x82,0);read(start,255);
    cmd(0x85,0);write(start,5);cmd(0x82,0);read(start,255);
    assert(!bus.dev->HasRetailSave(code));
    cmd(0x85,0);cmd(0xd6,0);assert(bus.buf[0]==0x30);
    for(unsigned i=0;i<4;i++)write(start,i+10);
    cmd(0x82,0);cmd(0xd6,0);assert(bus.buf[0]==0x20);
    for(unsigned i=0;i<4;i++)read(start+512*i,i+10);
    cmd(0xb7,start+4094,4);
    assert(bus.buf[0]==255 && bus.buf[1]==255 && bus.buf[2]==10 && bus.buf[3]==10);
    cmd(0x8b,0);read(start,255);
    unsigned last=start+size-0x20000;
    cmd(0xb2,last);cmd(0x85,0);
    for(unsigned i=0;i<4;i++)write(last,0x55);
    cmd(0x82,0);read(last,255);
    cmd(0xb7,start+size-2048);assert(bus.buf[0]==0xec);
    assert(bus.dev->SaveWrites==1);
    cmd(0xb2,start);cmd(0x85,0);write(start,42);
    auto snap=bus.dev->Snapshot();
    auto corrupt=snap;
    corrupt[corrupt.size()-5]^=1;
    assert(!bus.dev->Restore(corrupt));
    corrupt.pop_back();
    assert(!bus.dev->Restore(corrupt));
    auto clone=bus.dev->Restore(snap);assert(clone);
    bus.dev=std::move(clone);
    for(unsigned i=1;i<4;i++)write(start,42);
    cmd(0x82,0);read(start,42);
    bus.dev.reset();
    bus.dev=NCard::Open(base,id,name.c_str());assert(bus.dev);
    select();cmd(0xb2,start);read(start,10);
    Bytes saved(size);
    assert(bus.dev->ExportRetail(code,saved.data(),size));
    assert(saved[0]==10 && saved[2047]==13 && saved[size-2048]==0xec);
    assert(!bus.dev->ImportRetail(code,saved.data(),size));
    assert(!bus.dev->HasRetailSave("TEST"));
    assert(!bus.dev->HasRetailSave(index==1?"UORE":"UXBP"));
    assert(!bus.dev->ExportRetail(code,saved.data(),size-1));
    cmd(0x85,0);write(start,99);cmd(0x82,0);read(start,10);
    bus.dev.reset();
    // Simulate an interrupted record on this disposable journal.
    FILE* f=std::fopen(name.c_str(),"ab");
    assert(f && std::fputc(1,f)==1 && !std::fclose(f));
    assert(!NCard::Open(base,id,name.c_str()));
    printf("PASS %.4s %u MiB, write gate, discard, commit, wrap, protected tail, checkpoint and reopen\n",code,size>>20);
}
int main(int argc,char** argv)
{
    assert(argc==3);
    unsigned index=0;
    for(auto code:{"UXBP","UORP","UORE","UORJ","AXBJ","USKV"}) {
        ++index;
        trial(argv[1],argv[2],code,(index==6?64:index==1||index==5?8:16)<<20,index);
    }
}
