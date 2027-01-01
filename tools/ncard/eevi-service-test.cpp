// SPDX-License-Identifier: GPL-3.0-or-later
// Invoked exclusively with the pseudo-terminal from eevi-test.py.
#include "bus.h"
#include "../../src/NCardEevi.h"
namespace melonDS::NDSCart {
struct NCardDrive {
    static bool enable(NCard& cart) {return cart.reader->beginStorage();}
};
}
#include <filesystem>
int main(int argc,char **argv) {
    assert(argc==3 && !strncmp(argv[1],"/dev/pts/",9));
    std::string mode=argv[2];
    bool storage=mode.find("service-drive")==0;
    bool small=mode.find("-64")!=std::string::npos;
    unsigned block=small?64:128;
    bool snapshot=mode=="service-snapshot" || mode=="service-snapshot-new";
    std::string path=storage?"eevicart:"+std::string(argv[1]):(snapshot?"eevisave:":"eeviwrite:")+std::string(argv[1]);
    Bus b{NCard::Open(path.c_str(),0)};
    if (mode=="service-pattern" || mode=="service-unstable" || mode=="service-firmware") return b.dev?1:0;
    if (storage) {
        assert(b.dev && melonDS::NDSCart::NCardDrive::enable(*b.dev));
        assert(!std::filesystem::exists("EeviBackup-1/sram.bin"));
        if (mode=="service-drive-protected") {
            b.erase(64*block-block);
            assert(b.dev->ReaderFailed() && !b.dev->Erases);
            return 0;
        }
    } else {
        assert(b.dev && std::filesystem::file_size("EeviBackup-1/sram.bin")==262144);
        assert(b.dev->Snapshot().empty());
        if (mode=="service-protected") {
            b.erase(0);
            assert(b.dev->ReaderFailed() && !b.dev->Erases);
            return 0;
        }
        b.control(0x0d000000);
        Byte cmd[8]={0,8};
        assert(b.dev->Start(cmd,b.buf,512)==0 && b.buf[4]==2);
        Byte first[8]={0x87,8,0,0,4,0,0xaa};
        b.dev->Start(first,b.buf,4);
        if (mode=="service-bad-save" || mode=="service-removed" || mode=="service-stale") return b.dev->ReaderFailed()?0:1;
        assert(!b.dev->ReaderFailed());
        b.control(0x0d210000);
        if (snapshot) return 0;
    }
    NCard::Page page;
    page.fill(255);
    page[17]=0;
    b.programRecord(0x4000,page.data(),page.data()+2048);
    if (mode=="service-bad-page") return b.dev->ReaderFailed() && !b.dev->Programs?0:1;
    assert(!b.dev->ReaderFailed() && b.dev->Programs==1);
    b.erase(0x4000);
    if (mode=="service-bad-erase") return b.dev->ReaderFailed() && !b.dev->Erases?0:1;
    assert(!b.dev->ReaderFailed() && b.dev->Erases==1);
    assert(std::filesystem::file_size("EeviBackup-1/block-02000000.bin")==block*2112);
}
