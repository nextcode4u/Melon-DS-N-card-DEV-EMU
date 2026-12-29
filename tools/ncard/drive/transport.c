// SPDX-License-Identifier: GPL-3.0-or-later
// Host transport for nrioTool's actual FTL. One serialized mount per process.
#include <string.h>
#include "ftl/state.h"
#include "ftl/mapping.h"
#include "ftl/ftl.h"
#include "ftl/read-stats.h"
#include "card/bus.h"
#include "card/fifo.h"
#include "card/nand_ecc.h"
#include "nand/checked_read.h"

extern uint32_t drive_id(void);
extern bool drive_page(uint32_t row, uint8_t *dst);
extern bool drive_commit(uint32_t row, const uint8_t *src);
static u8 current[2112] ALIGN(4), pending[2112] ALIGN(4);
static unsigned staged;
static u32 target;
int nrio_read_nand_id(u32 *id) { *id=drive_id(); return 1; }
u8 nrio_read_status(void) { return nrio_bus_fault ? 0xc1 : 0xc0; }

void nrio_fifo_ecc(const u8 *input, u8 *ecc)
{
    // The public sector callbacks bounce unaligned buffers before ECC I/O.
    u32 scratch[128], *words=scratch;
    memcpy(words,input,sizeof scratch);
    u32 all = 0, bit0 = 0, bit1 = 0, bit2 = 0, row = 0;
    bool odd = false;
    for (unsigned i = 0; i < 128 / 8; ++i, words += 8) {
        const u32 w0 = words[0], w1 = words[1], w2 = words[2], w3 = words[3];
        const u32 w4 = words[4], w5 = words[5], w6 = words[6], w7 = words[7];
        const u32 group = w0 ^ w1 ^ w2 ^ w3 ^ w4 ^ w5 ^ w6 ^ w7;
        bit0 ^= w1 ^ w3 ^ w5 ^ w7;
        bit1 ^= w2 ^ w3 ^ w6 ^ w7;
        bit2 ^= w4 ^ w5 ^ w6 ^ w7;
        all ^= group;
        if (odd_parity(group)) {
            row ^= i;
            odd = !odd;
        }
    }
    finish_ecc(ecc, all, bit0, bit1, bit2, row, odd);
}

void nrio_read_nand_spare(u32 *dst)
{
    if (!drive_page(nrio_nand_address/2048,current)) nrio_latch_bus_fault();
    else memcpy(dst,current+2048,64);
}

void nrio_read_nand_sector(u32 *dst,u32 sector)
{
    memcpy(dst,current+512*sector,512);
}

void nrio_read_nand_sector_with_ecc(u8 *dst,u32 sector,u8 *ecc)
{
    memcpy(dst,current+512*sector,512);
    // Refuse to copy damaged data into a replacement block.
    if (nrio_check_sector(dst,current+2048+16*sector)>=3) nrio_latch_bus_fault();
    nrio_fifo_ecc(dst,ecc);
}

void nrio_write_nand_sector_raw(const u8 *src,u32 sector)
{
    if (!sector) {
        memset(pending,0xff,sizeof pending);
        staged=0;
        target=nrio_nand_address;
    }
    if (target!=nrio_nand_address || sector!=staged || sector>=4) {
        nrio_latch_bus_fault();
        return;
    }
    memcpy(pending+sector*512,src,512);
    ++staged;
}

void nrio_write_nand_sector_with_ecc(const u8 *src,u32 sector,u8 *ecc)
{
    nrio_write_nand_sector_raw(src,sector);
    nrio_fifo_ecc(pending+sector*512,ecc);
}

void nrio_finish_nand_write(const u32 *spare)
{
    memcpy(pending+2048,spare,64);
    if (!staged || target!=nrio_nand_address || !drive_commit(target/2048,pending))
        nrio_latch_bus_fault();
    staged=0;
}

void nrio_erase_nand_block(void)
{
    if (!drive_commit(nrio_nand_address/2048,NULL)) nrio_latch_bus_fault();
}

u32 drive_start(void)
{
    nrio_browser_ecc=true;
    return nrio_ftl_init(0) ? nrio_sector_capacity : 0;
}

bool drive_read(u32 sector,u32 count,u8 *dst)
{
    if (sector>=nrio_sector_capacity || count>nrio_sector_capacity-sector) return false;
    nrio_new_sector_request=1;
    nrio_sector_count=count;
    // Avoid the 32-bit ARM pointer ABI of nrio_ftl_read.
    for (unsigned i=0;i<count;i++) {
        nrio_current_sector=sector+i;
        nrio_read_buffer=dst+512*i;
        nrio_read_sector_with_mapping();
        if (!nrio_sector_capacity) return false;
    }
    return true;
}

bool drive_write(u32 sector,u32 count,const u8 *src)
{
    // Use the driver's sector writer with a native pointer. The host
    // transport accepts unaligned input and never retries a latched fault.
    if (!count || sector>=nrio_sector_capacity || count>nrio_sector_capacity-sector)
        return false;
    nrio_cached_logical_page=~0u;
    for (unsigned attempt=0;attempt<3;attempt++) {
        nrio_current_sector=sector;
        nrio_sector_count=count;
        nrio_new_sector_request=1;
        bool replaced=false;
        for (unsigned i=0;i<count;i++) {
            nrio_write_buffer=src+512*i;
            int status=nrio_write_sector_with_mapping();
            if (!nrio_sector_capacity || nrio_bus_fault) return false;
            if (status==0x10) replaced=true;
            else if (status) return false;
        }
        if (!replaced) return true;
    }
    return false;
}
