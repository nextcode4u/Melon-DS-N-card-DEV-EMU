// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../src/NCardEevi.h"
int main(int argc,char **argv) {
    if (argc!=2) { std::fprintf(stderr,"Usage: EeviProbe PORT\n"); return 2; }
    melonDS::NDSCart::EeviReader reader;
    if (!reader.openPort(argv[1]) || !reader.probe()) return 1;
    std::array<uint8_t,2112> a,b;
    for (unsigned row:{0u,16u,128u,reader.pages-1}) {
        if (!reader.readPage(row,a.data()) || !reader.readPage(row,b.data()) || a!=b) {
            std::fprintf(stderr,"Cannot verify page %08X\n",row);
            return 1;
        }
    }
    std::puts("PASS: verified N-Card ID, DSGB header and repeated main + spare reads. No writes.");
}
