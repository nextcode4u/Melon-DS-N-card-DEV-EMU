// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../src/NCardEevi.h"
#include <algorithm>
namespace melonDS::NDSCart {
// Verify the physical lookup against independent raw page reads. No host
// copy of the map, cartridge contents or serial identifier is emitted.
struct EeviMapCheck {
    EeviReader& r;
    uint8_t reply[4]{};
    bool select(uint32_t arg) {
        return r.bus({0xc1,uint8_t(arg>>24),uint8_t(arg>>16),uint8_t(arg>>8),uint8_t(arg)},reply);
    }
    bool run() {
        std::array<uint8_t,2112> page;
        if (!r.bus({0x66},reply) || !select(0x0d210000) || !select(0x0fb00000) ||
            !select(r.setupWord())) return false;
        unsigned samples=0, zero=0, erased=0, other=0;
        for (uint32_t base:{0x300000,0x2e0000,0x2f0000,0x40000,0x340000,0x380000,0x3c0000}) {
            if (!select(0x07000000) || !select(0x08000000|base) || !select(0x09000000) ||
                !select(0x0fb40000)) return false;
            for (uint32_t addr : {0xa000u,0x02000000u,0x0ffffe00u,0x10000000u,0x1000a000u,
                    0x1ffffe00u,0x20000000u,0x2000a000u,0x2000d000u,0x20010000u,
                    0x4000a000u,0x8000a000u,0xfffffe00u}) {
                uint32_t at=base+(addr>>14)*4;
                if (!r.readPage(at/2048,page.data())) return false;
                uint32_t entry=r.word(page.data()+at%2048);
                uint32_t physical=(entry&0x7fffc000)|(addr&16383);
                if (physical/2048>=r.pages) continue;
                if (!r.readPage(physical/2048,page.data())) return false;
                const auto *ref=page.data()+physical%2048;
                // Uniform sectors do not distinguish a real transfer from idle bytes.
                if (std::all_of(ref,ref+512,[&](uint8_t x){return x==ref[0];})) continue;
                for (int i=0;i<5;i++) {
                    std::array<uint8_t,2048> data;
                    if (!r.bus({0xb7,uint8_t(addr>>24),uint8_t(addr>>16),uint8_t(addr>>8),
                                uint8_t(addr)},data.data(),data.size())) return false;
                    // ECR01 firmware 0.7.0, speed 4, no extra clocks.
                    if (std::memcmp(data.data()+790,ref,512)) {
                        std::fprintf(stderr,"B7 mismatch map %06X address %08X\n",base,addr);
                        return false;
                    }
                    samples++;
                }
                if (!entry) zero++;
                else if (entry==0xffffffff) erased++;
                else other++;
            }
        }
        std::printf("B7 matched %u reads across %u zero, %u erased and %u other entries.\n",
                    samples,zero,erased,other);
        // An erased linear entry targets the last chunk of a 2 GiB
        // address space. Smaller NAND cannot supply that reference.
        if (r.pages<1048576) {
            std::puts("In-range samples only. Out-of-range mapping is unverified.");
            return zero && other;
        }
        return zero && erased && other;
    }
    bool verify() {
        bool pass=run();
        // Return to startup state even if a data comparison failed.
        return r.reset() && pass;
    }
};
}
int main(int argc,char **argv) {
    const bool map = argc==3 && !std::strcmp(argv[2],"--check-map");
    if (argc!=2 && !map) { std::fprintf(stderr,"Usage: EeviProbe PORT [--check-map]\n"); return 2; }
    melonDS::NDSCart::EeviReader reader;
    if (!reader.openPort(argv[1]) || !reader.probe()) return 1;
    std::array<uint8_t,2112> a,b;
    for (unsigned row:{0u,16u,128u,reader.pages-1}) {
        if (!reader.readPage(row,a.data()) || !reader.readPage(row,b.data()) || a!=b) {
            std::fprintf(stderr,"Cannot verify page %08X\n",row);
            return 1;
        }
    }
    if (map && !melonDS::NDSCart::EeviMapCheck{reader}.verify()) {
        std::fprintf(stderr,"Map check failed or lacked distinct samples. Reconnect before retrying.\n");
        return 1;
    }
    std::puts("PASS: verified N-Card ID, DSGB header and repeated main + spare reads. No writes.");
    return 0;
}
