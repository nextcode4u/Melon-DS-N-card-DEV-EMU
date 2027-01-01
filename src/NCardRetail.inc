// SPDX-License-Identifier: GPL-3.0-or-later
// Identity fields adapted from src/NDSCart/CartRetailNAND.cpp, copyright 2016-2026 melonDS team.
// Lab extension for retail backup NAND. Keys are outside both physical
// page indices and the existing SRAM range. Slot numbers are persistent.
namespace {
struct RetailProfile { const char *code; unsigned base, size; };
constexpr RetailProfile RetailProfiles[]={
    {"",0,0},{"UXBP",0x07200000,0x800000},
    {"UORP",0x06a00000,0x1000000},{"UORE",0x06a00000,0x1000000},
    {"UORJ",0x00a00000,0x1000000},{"AXBJ",0x03200000,0x800000},
    {"USKV",0x03a00000,0x4000000}
};
constexpr unsigned RetailCount=sizeof RetailProfiles/sizeof *RetailProfiles;
constexpr unsigned BackupKey=0x40000000, Window=0x20000;
unsigned retailKey(unsigned slot,unsigned page) {return BackupKey|(slot<<16)|page;}
bool validRetailKey(unsigned key)
{
    unsigned slot=(key^BackupKey)>>16;
    return slot && slot<RetailCount && (key&65535)<(RetailProfiles[slot].size-Window)/2048;
}
// Same manufacturer and serial fields as the reference CartRetailNAND.
constexpr Byte retailID[48]={0xec,0xf1,0,0x95,0x40,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0xec,0,0x9e,0xa1,0x51,0x65,0x34,0x35,0x30,0x35,0x30,0x31,0x19,0x19,2,0xa};
}
void NCard::SelectRetail()
{
    retail={};
    if (map<0x300000 || map>=0x400000) return;
    Byte entry[4], h[512];
    if(!Read(map,entry,4)) return;
    unsigned at=le(entry);
    if(!at || at%0x4000 || at>=pages*Main || !Read(at,h,sizeof h))return;
    for(unsigned i=1;i<RetailCount;i++) {
        const auto& p=RetailProfiles[i];
        const unsigned unit=i==6?3:0, exponent=i==4?8:i==5?9:10;
        if(!std::memcmp(h+12,p.code,4) && h[18]==unit && h[20]==exponent &&
           (unsigned(h[150])+(unsigned(h[151])<<8))*(unit?0x80000u:Window)==p.base) {
            retail.slot=i;
            if(trace)std::fprintf(stderr,"NCard: retail NAND %.4s size=%u journal=%d\n",p.code,p.size,int(log!=nullptr));
            return;
        }
    }
}
bool NCard::ReadRetail(unsigned slot,unsigned offset,Byte* dst,unsigned length) const
{
    if (!slot || slot>=RetailCount) return false;
    unsigned size=RetailProfiles[slot].size;
    if(offset>size || length>size-offset)return false;
    while(length) {
        unsigned page=offset/Main, col=offset%Main;
        unsigned take=std::min(length,Main-col);
        auto it=overlay.find(retailKey(slot,page));
        if (it!=overlay.end()) std::memcpy(dst,it->second.data()+col,take);
        else {
            std::memset(dst,255,take);
            if(page==size/Main-1 && col<16)
                std::memcpy(dst,retailID+24+col,std::min(take,16-col));
        }
        offset+=take; dst+=take; length-=take;
    }
    return true;
}
bool NCard::ExportRetail(const char* code,Byte* dst,unsigned length) const
{
    for(unsigned slot=1;slot<RetailCount;slot++)
        if(!std::strcmp(code,RetailProfiles[slot].code) && length==RetailProfiles[slot].size)
            return ReadRetail(slot,0,dst,length);
    return false;
}
unsigned NCard::RetailSize(const char* code)
{
    if(code)for (unsigned i=1;i<RetailCount;i++)
        if(!std::strcmp(code,RetailProfiles[i].code))return RetailProfiles[i].size;
    return 0;
}
bool NCard::HasRetailSave(const char* code) const
{
    for(unsigned i=1;i<RetailCount;i++)
        if(!std::strcmp(code,RetailProfiles[i].code))
            for(const auto &item:overlay)
                if((item.first&0xffff0000u)==retailKey(i,0))return true;
    return false;
}
bool NCard::ImportRetail(const char* code,const Byte* src,unsigned length)
{
    if(!length || length!=RetailSize(code) || !src || HasRetailSave(code))return false;
    unsigned slot=1;
    while(slot<RetailCount && std::strcmp(code,RetailProfiles[slot].code))++slot;
    if(slot==RetailCount)return false;
    Page page;
    page.fill(255);
    for(unsigned offset=0;offset<length-Window;offset+=Main) {
        // Fresh saves read as erased NAND. Keep page zero even for an
        // entirely blank import so it remains exportable and cannot be
        // overwritten by a second import into this journal.
        if (offset && std::all_of(src+offset,src+offset+Main,
                                  [](Byte b){return b==0xff;})) continue;
        std::memcpy(page.data(),src+offset,Main);
        if(!Append(retailKey(slot,offset/Main),page.data(),Record))return false;
    }
    return true;
}
int NCard::RetailStart(const Byte *cmd,Byte* data,unsigned n)
{
    auto &r=retail;
    const auto& p=RetailProfiles[r.slot];
    unsigned addr=be(cmd+1);
    auto discard=[&] { r.address=r.used=0; r.enabled=false; };
    switch(cmd[0]) {
    case 0xb8:
        if(n==4) put(data,r.slot==6?0x48007fc2:r.slot==4?0x08001fc2:
                        r.slot==5?0x08003fc2:0x08007fc2);
        return 0;
    case 0xb2:
        discard();
        r.window=addr&0xfffe0000u;
        if(r.window<p.base || r.window>=p.base+p.size) {
            r.window=0;
            Unhandled(cmd,n,"nand-window");
        }
        return 0;
    case 0xd6:
        std::memset(data,(ioError?1:0x20)|(r.enabled?16:0),n);
        return 0;
    case 0x94:
        std::memset(data,0,n);
        std::memcpy(data,retailID,std::min(n,48u));
        return 0;
    case 0x85:
        discard();
        r.enabled=r.window!=0 && !ioError;
        return 0;
    case 0x81:
        if (!r.enabled || !n || n>Main-r.used || addr<r.window || addr-r.window>=Window ||
            addr%Main || (r.used && r.address!=addr)) {
            discard();
            Unhandled(cmd,n,"nand-write");
        } else r.address=addr;
        return 1;
    case 0x82:
        if(r.enabled && r.address && r.used==Main && r.address-p.base<p.size-Window) {
            Page page;
            page.fill(255);
            std::memcpy(page.data(),r.buffer.data(),Main);
            if(Append(retailKey(r.slot,(r.address-p.base)/Main),page.data(),Record)) {
                ++SaveWrites;
                if(trace)std::fprintf(stderr,"NCard: NAND save %.4s commit %08x\n",p.code,r.address);
            }
        } else if(r.used && r.used!=Main) Unhandled(cmd,n,"nand-short-commit");
        discard();
        return 0;
    case 0x84:
    case 0x8b:
        discard();
        if(cmd[0]==0x8b) r.window=0;
        return 0;
    case 0xb7:
        if(!r.window) {
            if(addr<p.base || addr>=p.base+p.size) return -1;
            std::memset(data,255,n);
            return 0;
        }
        if(addr<r.window || addr-r.window>=Window) {
            std::memset(data,255,n);
            return 0;
        }
        while(n) {
            unsigned take=std::min(n,4096-(addr&4095));
            ReadRetail(r.slot,addr-p.base,data,take);
            addr&=~4095u;
            data+=take; n-=take;
        }
        return 0;
    default: return -1;
    }
}
