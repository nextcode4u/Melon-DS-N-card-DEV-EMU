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
    uint8_t reply[5]{};

    bool read(unsigned row,Page& data) {
        return reader.readPage(row,data.data());
    }
    bool op(uint8_t code) {
        return reader.bus({0xd1,0x61,code},reply);
    }
    bool finish(uint8_t code) {
        if (!op(code)) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        for (int i=0;i<128;i++) {
            if (!reader.bus({0xc2,0x61,code},reply)) return false;
            if ((reader.word(reply)&0x80808080u)!=0x80808080u) continue;
            if (!op(0x70) || !reader.bus({0xd0},reply)) return false;
            std::printf("NAND status %02X\n",reply[0]);
            return (reply[0]&0xc1)==0xc0;
        }
        return false;
    }
    bool program(unsigned row,const Page& pattern) {
        if (row<first || row>=end || row%block || !op(0x80) ||
            !reader.bus({0xd1,0x55,0,0,uint8_t(row),uint8_t(row>>8)},reply,5)) return false;
        for (unsigned i=0;i<2048;i+=512) {
            uint8_t frame[527]={0xd3};
            frame[7]=pattern[i];
            reader.put(frame+8,512);
            frame[12]=8;
            frame[14]=4;
            std::memcpy(frame+15,pattern.data()+i+1,511);
            frame[526]=255;
            if (!reader.request(0x15,frame,sizeof frame,reply,1) || reply[0]!=1) return false;
        }
        for (unsigned i=2048;i<2112;i+=4)
            if (!reader.bus({0xd1,0x44,pattern[i],pattern[i+1],pattern[i+2],pattern[i+3]},reply)) return false;
        return finish(0x10);
    }
    bool erase(unsigned row) {
        return row>=first && row<end && !(row%block) && op(0x60) &&
            reader.bus({0xd1,0x53,uint8_t(row),uint8_t(row>>8)},reply,3) && finish(0xd0);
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
