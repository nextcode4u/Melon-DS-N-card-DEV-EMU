// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone lab test. Never link this translation unit into the emulator.
#include "bus.h"
#include "../../src/NCardEevi.h"
#include <algorithm>
#include <string>

namespace melonDS::NDSCart {
class EeviScratch {
    using Page=std::array<uint8_t,2112>;
    static constexpr unsigned first=0x600, end=0x800, block=128;
    friend class NCard;
    EeviReader& reader;
    explicit EeviScratch(EeviReader& device): reader(device) {}
    bool program(unsigned row,const Page& p) {
        return row>=first && row<end && !(row%block) && reader.program(row,p);
    }
    bool erase(unsigned row) {
        return row>=first && row<end && !(row%block) && reader.erase(row);
    }

    bool read(unsigned row,Page& data) {
        return reader.readPage(row,data.data());
    }
public:
    static bool run(const char *port,const std::string& consent) {
        Bus bus{NCard::Open((std::string("eevicart:")+port).c_str(),0x2555d5ec)};
        if (!bus.dev) return false;
        auto& cart=*bus.dev;
        EeviScratch scratch(*cart.reader);
        return scratch.exercise(bus,consent);
    }
private:
    bool exercise(Bus& bus,const std::string& consent) {
        Page blank,pattern,check;
        blank.fill(255);
        pattern=blank;
        for (unsigned i=0;i<2048;i++) pattern[i]=uint8_t(i*73+(i>>8)+17);
        // Leave factory bad-block markers untouched.
        std::memcpy(pattern.data()+2096,"EEVI_TEST_PAGE_1",16);
        std::vector<Page> before(end-first);
        unsigned selected=0;
        for (unsigned base=first;base<end;base+=block) {
            bool empty=true;
            for (unsigned i=base;i<base+block;i++) {
                if (!read(i,before[i-first])) return false;
                if (before[i-first]!=blank) empty=false;
            }
            printf("%06X %s\n",base*2048,empty?"erased":"occupied");
            char flag[40];
            std::snprintf(flag,sizeof flag,"--test-erased-block=%06X",base*2048);
            if (empty && consent==flag) selected=base;
        }
        for (unsigned i=end;i-->first;)
            if (!read(i,check) || check!=before[i-first]) return false;
        if (consent.empty()) return true;
        if (!selected) return false;
        printf("Testing one erased block at %06X\n",selected*2048);
        fflush(stdout);
        bus.dev->scratchRow=selected;
        bus.programRecord(selected,pattern.data(),pattern.data()+2048);
        if (bus.dev->ReaderFailed() || bus.dev->Programs!=1) return false;
        bus.readRecord(selected,check.data(),check.data()+2048);
        if (check!=pattern || bus.dev->ReaderFailed()) return false;
        for (int pass=0;pass<2;pass++) {
            for (unsigned i=first;i<end;i++) {
                if (!read(i,check)) return false;
                auto& expected=i==selected && !pass ? pattern : before[i-first];
                if (check!=expected) {
                    auto pos=std::mismatch(check.begin(),check.end(),expected.begin()).first-check.begin();
                    fprintf(stderr,"Mismatch row %06X byte %u\n",i,unsigned(pos));
                    return false;
                }
            }
            if (!pass) {
                puts("Page and spare verified. Restoring the erased block.");
                bus.dev->scratchErase=true;
                bus.erase(selected);
                if (bus.dev->ReaderFailed() || bus.dev->Erases!=1) return false;
            }
        }
        puts("PASS entire game map window restored");
        return true;
    }
};
// Only the standalone harness can arm a single program and one restore.
bool NCard::CommitScratch(uint32_t page,const Page* data)
{
    if (!reader || page!=scratchRow || chip!=0x2555d5ec || block!=128) return false;
    EeviScratch test(*reader);
    if (data) return !scratchErase && !Programs && test.program(page,*data);
    if (!scratchErase || Programs!=1 || Erases) return false;
    scratchRow=~0u;
    return test.erase(page);
}
}
int main(int argc,char** argv) {
    if (argc!=2 && (argc!=3 || std::strncmp(argv[2],"--test-erased-block=",20))) {
        puts("Usage: eevi-scratch PORT [--test-erased-block=HEXADDRESS]");
        return 2;
    }
    if (melonDS::NDSCart::EeviScratch::run(argv[1],argc==3?argv[2]:"")) return 0;
    fputs("Stopped. Check media before retrying. A test page may remain if programming started.\n",stderr);
    return 1;
}
