// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "format/runtime.h"
#ifdef __cplusplus
}
#endif

// Some stock 64 KiB FAT16 volumes include a short tail beyond the FAT.
// Match the formatter's BPB, not just the OEM string. Exclude only the
// unaddressable tail, without changing any on-cart addresses or metadata.
static inline uint32_t ncard_volume_limit(const uint8_t *boot,uint32_t capacity)
{
    uint8_t reference[512];
    if (memcmp(boot+3,"DSGBAFLS",8) || boot[13]!=128 || boot[510]!=0x55 || boot[511]!=0xaa ||
        !udisk_build_volume_boot_sector(capacity,reference) ||
        memcmp(boot+11,reference+11,27)) return capacity;
    const uint32_t fat=boot[22]+256u*boot[23];
    const uint32_t first=boot[14]+256u*boot[15]+2*fat+128;
    if (first>=capacity || (capacity-first)/128<4085 || fat*256<4087) return capacity;
    const uint32_t limit=first+(fat*256-2)*128;
    return limit<capacity ? limit : capacity;
}
