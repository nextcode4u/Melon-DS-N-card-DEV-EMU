// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../src/NCardTwlHash.h"
#include <cassert>
#include <cstdio>

struct Memory
{
    unsigned char data[4096]{};
    unsigned allowed=3;
    bool accessible(uint32_t, uint32_t, unsigned access) { return (allowed & access) == access; }
    unsigned index(uint32_t a) {
        assert(a-0x02000000u < sizeof(data));
        return a-0x02000000u;
    }
    uint8_t ARM9Read8(uint32_t a) { return data[index(a)]; }
    void ARM9Write8(uint32_t a, uint8_t v) { data[index(a)] = v; }
    uint32_t ARM9Read32(uint32_t a) {
        uint32_t v;
        std::memcpy(&v,data+index(a),4);
        return v;
    }
    void ARM9Write32(uint32_t a, uint32_t v) { std::memcpy(data+index(a),&v,4); }
};

int main()
{
    Memory mem;
    constexpr unsigned base=0x02000000;
    auto call=[&](unsigned svc,unsigned a,unsigned b=0,unsigned n=0) {
        uint32_t args[]={a,b,n};
        return melonDS::NCardTwl::Hash(mem,svc,args);
    };
    assert(call(0x24,base));
    std::memcpy(mem.data+512,"abc",3);
    assert(call(0x25,base,base+512,1));
    std::memcpy(mem.data+128,mem.data,100);
    assert(call(0x25,base+128,base+513,2));
    assert(call(0x26,base+256,base+128));
    assert(!std::memcmp(mem.data+256,"\xa9\x99\x3e\x36\x47\x06\x81\x6a\xba\x3e\x25\x71\x78\x50\xc2\x6c\x9c\xd0\xd8\x9d",20));
    std::memset(mem.data+512,'a',2000);
    assert(call(0x24,base));
    for (unsigned i=0;i<500;++i) assert(call(0x25,base,base+512,2000));
    assert(call(0x26,base+256,base));
    assert(!std::memcmp(mem.data+256,"\x34\xaa\x97\x3c\xd4\xc4\xda\xa4\xf6\x1e\xeb\x2b\xdb\xad\x27\x31\x65\x34\x01\x6f",20));
    assert(!call(0x24,0x02fffffc));
    assert(!call(0x25,base,base,~0u));
    assert(!call(0x26,0xfffffff0,base));
    mem.allowed=1;
    assert(!call(0x26,base+256,base));
    assert(!call(0x24,base));
    mem.allowed=3;
    mem.data[92]=64;
    assert(!call(0x26,base+256,base));
    mem.data[96]=1;
    assert(!call(0x24,base));
    puts("PASS TWL streaming hash vectors, copied contexts, bounds and callbacks");
}
