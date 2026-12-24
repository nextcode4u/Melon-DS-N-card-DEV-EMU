// SPDX-License-Identifier: GPL-3.0-or-later
// DS test guest. The entry address doubles as the return vector used by
// safe mode. Only the guest reads ROM bytes and starts the two processors.
#include <stdint.h>
#define R32(a) (*(volatile uint32_t *)(a))
#define CTRL R32(0x040001a4)
#define HEADER ((volatile uint32_t *)0x027ffe00)
#define STATUS R32(0x0232fff0)
#define SYNC R32(0x0232fff4)

__attribute__((naked, section(".start"))) void start(void)
{
    __asm__ volatile("ldr sp, =0x0232ff00\n b loader");
}
static __attribute__((noreturn)) void stop(unsigned why)
{
    STATUS = why;
    // Visible failure even if tracing is off.
    R32(0x04000000) = 0x00010000;
    *(volatile uint16_t *)0x05000000 = 0x001f;
    for (;;)
    {
    }
}
static void transfer(unsigned op, unsigned addr, unsigned flags, volatile uint32_t *dst, unsigned bytes)
{
    volatile uint8_t *cmd = (volatile uint8_t *)0x040001a8;
    unsigned timeout = 1000000;
    while (CTRL >> 31)
        if (!--timeout)
            stop(1);
    *(volatile uint16_t *)0x040001a0 = 0x8000;
    cmd[0] = op;
    for (unsigned i = 0; i < 4; i++)
        cmd[1 + i] = addr >> (24 - 8 * i);
    cmd[5] = cmd[6] = cmd[7] = 0;
    CTRL = flags;
    unsigned n = 0;
    do
    {
        if (CTRL & (1u << 23))
        {
            uint32_t word = R32(0x04100010);
            if (n < bytes)
                dst[n >> 2] = word;
            n += 4;
        }
        if (!--timeout)
            stop(2);
    } while (CTRL >> 31);
    if (n < bytes)
        stop(3);
}
static void section(unsigned k)
{
    unsigned off = HEADER[k], dest = HEADER[k + 2], size = HEADER[k + 3];
    // A short ARM7 wait stub points back into the running ARM7's
    // private RAM. ARM9 can consume it but cannot write that RAM.
    if (k == 12 && dest == 0x03800000 && HEADER[13] == dest && size == 56)
    {
        uint32_t stub[14];
        transfer(0xb7, off, 0xa0000000 | SYNC, stub, 56);
        if (stub[12] != 0x027ffe60 || stub[13] != SYNC)
            stop(7);
        return;
    }
    if (!size || (off | dest | size) & 3 || off < 512 || off >= 0x10000000 || size > 0x10000000 - off ||
        dest < 0x02000000 || dest >= 0x023ff000 || size > 0x023ff000 - dest ||
        (dest < 0x02330000 && dest + size > 0x02320000))
        stop(k == 8 ? 5 : 6);
    for (unsigned i = 0; i < size; i += 512)
        transfer(0xb7, off + i, 0xa0000000 | SYNC, (volatile uint32_t *)(dest + i),
                 size - i < 512 ? size - i : 512);
}
void loader(void)
{
    R32(0x04000208) = 0;
    R32(0x04000210) = 0;
    *(volatile uint16_t *)0x04000204 &= ~0x800;
    STATUS = 0;
    uint32_t page[128];
    transfer(0, 0x8800, 0xa13f1fff, page, 512);
    SYNC = page[13] == 0x1118027e ? 0x1118027e : 0x1918027e;
    transfer(0, 0, 0xa13f1fff, page, 512);
    if (page[0] != 0x42475344 || (page[1] & 255) != 0x41 ||
        (page[2] != 0x10830000 && page[2] != 0x10430000))
        stop(4);
    transfer(0x66, 0, 0xa7586000, page, 4);
    transfer(0xc1, 0x0d210000, 0xa7020000, page, 4);
    transfer(0xc1, 0x0fb00000, 0xa7020000, page, 4);
    transfer(0xc1, page[2], 0xa7020000, page, 4);
    transfer(0xb7, 0, 0xa0000000 | SYNC, HEADER, 0x170);
    section(8);
    section(12);
    unsigned entry = HEADER[9];
    for (unsigned k = 8; k <= 12; k += 4)
    {
        unsigned pc = HEADER[k + 1] & ~1u;
        if (pc < HEADER[k + 2] || pc - HEADER[k + 2] >= HEADER[k + 3])
            stop(8);
    }
    HEADER[24] = SYNC;
    __asm__ volatile("bx %0" ::"r"(entry) : "memory");
    __builtin_unreachable();
}
