// SPDX-License-Identifier: GPL-3.0-or-later
// Replay published B7 reads against an independent XOV file after guest exit.
#include "../../src/NCard.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
using melonDS::NDSCart::NCard;
using Byte=unsigned char;
static unsigned le(const Byte* p)
{
    return unsigned(p[0]) | unsigned(p[1])<<8 | unsigned(p[2])<<16 | unsigned(p[3])<<24;
}
static unsigned slot(const char* text)
{
    size_t end=0;
    auto value=std::stoul(text,&end,16);
    if(text[end] || value<0x300000 || value>=0x400000 || value%0x20000)
        throw std::invalid_argument("invalid map slot");
    return value;
}
int main(int argc,char** argv) try {
    if(argc!=4 && argc!=5) {
        std::fprintf(stderr,"MapCheck CART GAME.XOV LOWER_HEX [UPPER_HEX]\n");
        return 2;
    }
    std::filesystem::path folder=argv[1];
    auto journal=folder/"changes.ncs";
    std::string chip;
    if(!std::filesystem::is_regular_file(journal) || !(std::ifstream(folder/"id.txt")>>chip))return 2;
    std::ifstream in(argv[2],std::ios::binary);
    Byte index[16384],expected[512],seen[512];
    if(!in.read((char*)index,sizeof index) || std::memcmp(index,"XOV1",4))return 2;
    unsigned count=le(index+8),size=le(index+4);
    if(!count || count>640 || size>0x20000000 || std::filesystem::file_size(argv[2])!=(count+1)*16384u)return 2;
    unsigned lower=slot(argv[3]),upper=argc==5?slot(argv[4]):0;
    if(lower==upper || (size>0x10000000)!=bool(upper))return 2;
    auto cart=NCard::Open((folder/"nand.bin").string().c_str(),std::stoul(chip,nullptr,0),journal.string().c_str());
    if(!cart)return 2;
    unsigned prev=0;
    for(unsigned i=0;i<count;i++) {
        unsigned chunk=le(index+16+i*12);
        if(chunk<2 || chunk<=prev || chunk>=32765 || chunk>=size/16384)return 2;
        prev=chunk;
        unsigned bank=chunk>=16384?upper:lower, local=chunk%16384;
        if(local<2)local+=16382;
        // Matching padding alone cannot validate a zero or erased entry.
        Byte entry[4];
        if (!cart->Read(bank+4*local,entry,4) || !le(entry) || le(entry)%16384 ||
            le(entry)>=0x80000000u) {
            std::fprintf(stderr,"Invalid entry %u in map %06x\n",local,bank);
            return 1;
        }
        for(unsigned arg:{0x07000000u,0x08000000u|bank,0x09000000u,0x0fb40000u}) {
            Byte cmd[8]={0xc1,Byte(arg>>24),Byte(arg>>16),Byte(arg>>8),Byte(arg)};
            if(cart->Start(cmd,seen,4) || cart->Unknown)return 2;
        }
        for(unsigned pos=0;pos<16384;pos+=512) {
            unsigned addr=local*16384+pos;
            Byte cmd[8]={0xb7,Byte(addr>>24),Byte(addr>>16),Byte(addr>>8),Byte(addr)};
            if(!in.read((char*)expected,512))return 2;
            if(cart->Start(cmd,seen,512) || cart->Unknown || std::memcmp(expected,seen,512)) {
                std::fprintf(stderr,"Mismatch at %08x in map %06x\n",chunk*16384+pos,bank);
                return 1;
            }
        }
    }
    std::printf("PASS %u chunks, %u mapped sectors match overlay data\n",count,count*32);
    return 0;
} catch(const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 2;
}
