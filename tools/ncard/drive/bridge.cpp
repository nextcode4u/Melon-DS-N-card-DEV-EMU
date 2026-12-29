// SPDX-License-Identifier: GPL-3.0-or-later
#include "NCard.h"
#include "NCardEevi.h"
#include "FATIO.h"
#include "../volume-limit.h"
#include <memory>
#include <atomic>
#include <cstring>

extern "C" {
uint32_t drive_start();
bool drive_read(uint32_t,uint32_t,uint8_t*);
bool drive_write(uint32_t,uint32_t,const uint8_t*);
}

namespace melonDS::NDSCart {
struct NCardDrive {
    static inline std::unique_ptr<NCard> card;
    static inline bool writing=false;
    static bool enableStorage() {
        if (!card->reader) return card->log!=nullptr;
#ifdef NCARD_EEVI_SERVICE
        return card->reader->beginStorage();
#else
        return false;
#endif
    }
    static uint32_t id() {return card->chip;}
    static bool read(uint32_t row,uint8_t *dst) {
        auto page=card->Load(row);
        if (!page) return false;
        std::memcpy(dst,page->data(),page->size());
        return true;
    }
    static bool commit(uint32_t row,const uint8_t *data) {
        auto &dev=*card;
        // This entry point cannot program a boot, table or service block.
        if (!writing || dev.ioError || row<64*dev.block || row>=dev.pages ||
            (!data && row%dev.block) || (!dev.reader && !dev.log)) return false;
        dev.row=row;
        if (!dev.reader && (row/dev.block==dev.badBlock ||
            (data ? ++dev.programAttempts==dev.failProgram : ++dev.eraseAttempts==dev.failErase))) {
            dev.TraceFault(data ? "drive program" : "drive erase");
            return false;
        }
        if (data) std::memcpy(dev.staged.data(),data,dev.staged.size());
        dev.Queue(data ? NCard::Pending::Program : NCard::Pending::Erase);
        return !dev.failed && !dev.ioError;
    }
};
}

using Drive=melonDS::NDSCart::NCardDrive;
extern "C" uint32_t drive_id() {return Drive::id();}
extern "C" bool drive_page(uint32_t row,uint8_t *dst) {return Drive::read(row,dst);}
extern "C" bool drive_commit(uint32_t row,const uint8_t *data) {return Drive::commit(row,data);}

static FATFS volume;
static std::atomic<bool> ioFailed{false};
bool driveHealthy() { return !ioFailed; }

// Compare logical allocation entries only. Some formatters leave arbitrary
// padding after the last cluster. FAT32 reserves the high four bits.
static bool mirrorsAgree()
{
    const unsigned bits=volume.fs_type==FS_FAT12 ? 12 :
                        volume.fs_type==FS_FAT16 ? 16 : 32;
    const uint64_t end=uint64_t(volume.n_fatent)*bits;
    if (end>uint64_t(volume.fsize)*4096 || (volume.n_fats!=1 && volume.n_fats!=2)) {
        std::fprintf(stderr,"Unexpected FAT bounds. Opening read-only.\n");
        return false;
    }
    if (volume.n_fats==1) return true;
    uint8_t a[512],b[512];
    for (unsigned i=0;uint64_t(i)*4096<end;++i) {
        for (unsigned mirror=0;mirror<2;mirror++) {
            unsigned sector=volume.fatbase+i+mirror*volume.fsize;
            if (!drive_read(sector,1,mirror?b:a)) {
                std::fprintf(stderr,"FAT %u read failed at sector %u. Retrying read-only.\n",mirror+1,sector);
                ioFailed=true;
                return false;
            }
        }
        for (unsigned j=0;j<512;++j) {
            uint64_t pos=uint64_t(i)*4096+j*8;
            if (pos>=end) break;
            unsigned mask=(end-pos<8 || (bits==32 && j%4==3))?0x0f:0xff;
            unsigned diff=(a[j]^b[j])&mask;
            if (!diff) continue;
            unsigned entry=unsigned((pos+__builtin_ctz(diff))/bits);
            std::fprintf(stderr,"FAT%u copies differ at entry %u (sectors %u and %u). "
                "Opening read-only. Back up your files and run Check Cart in nrioTool.\n",
                bits,entry,unsigned(volume.fatbase+i),unsigned(volume.fatbase+i+volume.fsize));
            return false;
        }
    }
    return true;
}

bool mountCart(const char *source,uint32_t chip,const char *journal,bool &writable)
{
    using namespace melonDS;
    auto &card=Drive::card;
    card=NDSCart::NCard::Open(source,chip,journal);
    if (!card) return false;

    unsigned capacity=drive_start();
    if (!capacity) {
        std::fprintf(stderr,"Cannot read the N-Card block map. Run Check Cart in nrioTool.\n");
        return false;
    }
    ff_disk_read_cb read=[capacity](BYTE *p,LBA_t start,UINT count)->UINT {
        if (ioFailed || !drive_read(start,count,p)) {
            ioFailed=true;
            return 0;
        }
        if (!start && count) {
            uint32_t limit=ncard_volume_limit(p,capacity);
            if (limit<capacity) {
                std::fprintf(stderr,"Stock FAT16: excluding %u sectors beyond the table. Boot sector unchanged.\n",
                             capacity-limit);
                for (unsigned i=0;i<4;i++) p[32+i]=uint8_t(limit>>(8*i));
            }
        }
        return count;
    };
    ff_disk_open(read,{},capacity);
    if (f_mount(&volume,"0:",1)!=FR_OK) {
        std::fprintf(stderr,"Cannot mount FAT. Use nrioTool to inspect the cartridge.\n");
        return false;
    }
    if (volume.database>=capacity || volume.n_fatent<3 ||
        uint64_t(volume.n_fatent-2)*volume.csize>capacity-volume.database) {
        std::fprintf(stderr,"Volume extends beyond the mapped cartridge. Run Check Cart.\n");
        return false;
    }
    if (writable && !mirrorsAgree()) {
        writable=false;
        if (ioFailed) {
            // A failed read latches the FTL. Only a new worker may retry it.
            return false;
        }
    }
    if (writable && !Drive::enableStorage()) return false;
    if (writable) {
        Drive::writing=true;
        ff_disk_open(read,[](const BYTE *p,LBA_t start,UINT count)->UINT {
            if (!start || ioFailed || !drive_write(start,count,p)) {
                ioFailed=true;
                return 0;
            }
            return count;
        },capacity);
    }
    std::fprintf(stderr,"N-Card volume ready (%s).\n",writable?"read and write":"READ ONLY");
    return true;
}

void unmountCart()
{
    f_mount(nullptr,"0:",0);
    melonDS::ff_disk_close();
    Drive::card.reset();
}
