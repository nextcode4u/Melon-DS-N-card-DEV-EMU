// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstdint>

// Optional interpreter probe, one per emulated ARM9. No ROM or save bytes.
namespace melonDS {
struct NCardBench
{
    unsigned issue=0, select=0, caller=0, target=0, sector=0, selects=0;
    uint64_t enter=0;

    NCardBench()
    {
        const char* p=std::getenv("MELONDS_NCARD_BENCH");
        if (!p || !*p) return;
        char extra;
        if (std::sscanf(p,"%8x,%8x,%8x%c",&issue,&select,&caller,&extra)!=3 ||
            !issue || !select || !caller || issue==select)
        {
            std::fprintf(stderr,"NCard: expected BENCH issue,select,caller in hex\n");
            issue=0;
        }
    }
    template<class System> void Observe(System& system,unsigned pc,const uint32_t* regs)
    {
        if (pc==issue && regs[0]==0xb7 && regs[14]==caller)
        {
            if (target) std::fprintf(stderr,"BENCH incomplete\n");
            enter=system.GetSysClockCycles(0);
            target=caller;
            sector=regs[1];
            selects=0;
        }
        else if (target && pc==select) ++selects;
        else if (target && (pc&~1u)==(target&~1u))
        {
            const uint64_t end=system.GetSysClockCycles(0);
            if (end>=enter)
                std::fprintf(stderr,"BENCH %08x %u %llu\n",sector,selects,(unsigned long long)(end-enter));
            target=0;
        }
    }
};
}
