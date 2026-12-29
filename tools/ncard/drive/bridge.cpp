// SPDX-License-Identifier: GPL-3.0-or-later
#include "NCard.h"
#include "NCardEevi.h"
#include "FATIO.h"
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

bool mountCart(const char *source,uint32_t chip,const char *journal,bool writable)
{
    using namespace melonDS;
    auto &card=Drive::card;
    card=NDSCart::NCard::Open(source,chip,journal);
    if (!card) return false;
    if (writable && !journal && std::strncmp(source,"eeviwrite:",10)) return false;
    unsigned capacity=drive_start();
    if (!capacity) {
        std::fprintf(stderr,"Cannot read the N-Card block map. Run Check Cart in nrioTool.\n");
        return false;
    }
    ff_disk_write_cb sink;
    if (writable) sink=[](const BYTE *p,LBA_t start,UINT count)->UINT {
        if (ioFailed || !drive_write(start,count,p)) {
            ioFailed=true;
            return 0;
        }
        return count;
    };
    ff_disk_open([](BYTE *p,LBA_t start,UINT count)->UINT {
        if (ioFailed || !drive_read(start,count,p)) {
            ioFailed=true;
            return 0;
        }
        return count;
    },sink,capacity);
    if (f_mount(&volume,"0:",1)!=FR_OK) {
        std::fprintf(stderr,"Cannot mount FAT. Use nrioTool to inspect the cartridge.\n");
        return false;
    }
    if (volume.database>=capacity || volume.n_fatent<3 ||
        uint64_t(volume.n_fatent-2)*volume.csize>capacity-volume.database) {
        std::fprintf(stderr,"Volume extends beyond the mapped cartridge. Run Check Cart.\n");
        return false;
    }
    if (writable) {
        // Never let host writes silently resolve disagreeing FAT copies.
        if (volume.n_fats!=2 || volume.fsize>4096) {
            std::fprintf(stderr,"Unverified FAT layout. Try read-only mode.\n");
            return false;
        }
        uint8_t a[512], b[512];
        for (unsigned i=0;i<volume.fsize;i++) {
            if (!drive_read(volume.fatbase+i,1,a) ||
                !drive_read(volume.fatbase+i+volume.fsize,1,b) || std::memcmp(a,b,512)) {
                std::fprintf(stderr,"FAT copies differ or are unreadable. Mount read-only and run Check Cart.\n");
                return false;
            }
        }
        Drive::writing=true;
    }
    return true;
}

void unmountCart()
{
    f_mount(nullptr,"0:",0);
    melonDS::ff_disk_close();
    Drive::card.reset();
}
