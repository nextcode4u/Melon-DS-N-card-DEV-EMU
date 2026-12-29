// SPDX-License-Identifier: GPL-3.0-or-later
#include "bus.h"
int main(int argc, char** argv)
{
    assert(argc==3);
    std::string path=std::string("eevicart:")+argv[1];
    assert(!NCard::Open(path.c_str(),0,"forbidden.ncs"));
    Bus b{NCard::Open(path.c_str(),0)};
    if (!strcmp(argv[2],"reject")) return b.dev ? 1 : 0;
    assert(b.dev && b.dev->Snapshot().empty());
    Byte page[2048], spare[64];
    if (!strcmp(argv[2],"disconnect")) {
        assert(!b.dev->Read(0x2000000,page,4) && b.dev->ReaderFailed());
        assert(!b.dev->Read(0,page,4));
        return 0;
    }
    b.readRecord(0x10001,page,spare);
    assert(!memcmp(page,"\1\0\1\0",4) && spare[63]==0xab);
    b.erase(0x10000);
    b.program(0x10001,42);
    b.readRecord(0x10001,page,spare);
    assert(page[0]==42 && spare[0]==0x67 && !b.dev->ReaderFailed());
}
