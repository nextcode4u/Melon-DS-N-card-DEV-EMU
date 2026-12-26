// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic lab identity for native Slot-1 discovery. No firmware payload.
#pragma once
#include <stdint.h>
#include <string.h>

static inline void ncard_header_le(uint8_t *p, unsigned value, unsigned bytes)
{
    for (unsigned i = 0; i < bytes; ++i) p[i] = (uint8_t)(value >> (8*i));
}

static inline void ncard_lab_header(uint8_t *h, unsigned pages)
{
    memset(h, 0, 512);
    memcpy(h, "DSGBA PA", 8);
    h[10] = pages == 128 ? 0x83 : 0x43;
    h[11] = 0x10;
    memcpy(h + 12, "DSGBA0", 6);
    h[0x14] = 6;
    ncard_header_le(h + 0x60, 0x08586000, 4);
    ncard_header_le(h + 0x64, 0x08181e88, 4);
    ncard_header_le(h + 0x6e, 0x051e, 2);
    uint16_t crc = 0xffff;
    for (unsigned k = 0; k < 0x15e; ++k)
    {
        crc ^= h[k];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xa001 : 0);
    }
    ncard_header_le(h + 0x15e, crc, 2);
}
