// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstring>
#include "sha1/sha1.hpp"

namespace melonDS::NCardTwl
{
// Calico SvcSha1Context has five state words, a bit count, a fragment,
// its size and an optional guest callback. Keep the state in guest memory
// so games can copy contexts and resume them across frames and savestates.
template<class Memory>
bool Hash(Memory& mem, unsigned svc, const uint32_t* r)
{
    auto valid = [&](uint32_t addr, uint32_t size, unsigned access) {
        return addr >= 0x02000000 && addr < 0x03000000 && size <= 0x03000000 - addr &&
               mem.accessible(addr, size, access);
    };
    uint32_t ctx = svc == 0x26 ? r[1] : r[0];
    if (svc < 0x24 || svc > 0x26 || (ctx & 3) || !valid(ctx, 100, svc == 0x26 ? 1 : 3) ||
        mem.ARM9Read32(ctx + 96) != 0) return false;

    SHA1_CTX hash{};
    if (svc == 0x24)
        SHA1Init(&hash);
    else
    {
        for (unsigned i=0; i<5; ++i) hash.state[i] = mem.ARM9Read32(ctx + i*4);
        hash.count[0] = mem.ARM9Read32(ctx + 20);
        hash.count[1] = mem.ARM9Read32(ctx + 24);
        unsigned frag = (hash.count[0] >> 3) & 63;
        if ((hash.count[0] & 7) || mem.ARM9Read32(ctx + 92) != frag) return false;
        for (unsigned i=0; i<frag; ++i) hash.buffer[i] = mem.ARM9Read8(ctx + 28 + i);
        if (svc == 0x26)
        {
            if (!valid(r[0], 20, 2)) return false;
            unsigned char digest[20];
            SHA1Final(digest, &hash);
            for (unsigned i=0; i<20; ++i) mem.ARM9Write8(r[0]+i, digest[i]);
            return true;
        }
        if (!r[2]) return true;
        if (!valid(r[1], r[2], 1)) return false;
        unsigned char input[1024];
        for (unsigned offset=0; offset<r[2]; )
        {
            unsigned n = r[2]-offset;
            if (n > sizeof(input)) n = sizeof(input);
            for (unsigned i=0; i<n; ++i) input[i] = mem.ARM9Read8(r[1]+offset+i);
            SHA1Update(&hash, input, n);
            offset += n;
        }
    }
    for (unsigned i=0; i<5; ++i) mem.ARM9Write32(ctx + i*4, hash.state[i]);
    mem.ARM9Write32(ctx+20, hash.count[0]);
    mem.ARM9Write32(ctx+24, hash.count[1]);
    unsigned frag = (hash.count[0] >> 3) & 63;
    for (unsigned i=0; i<frag; ++i) mem.ARM9Write8(ctx + 28 + i, hash.buffer[i]);
    mem.ARM9Write32(ctx+92, frag);
    return true;
}
}
