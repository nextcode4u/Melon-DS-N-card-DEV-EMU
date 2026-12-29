// SPDX-License-Identifier: GPL-3.0-or-later
    bool op(uint8_t code) {
        return bus({0xd1,0x61,code},reply);
    }
    bool finish(uint8_t code) {
        if (!op(code)) return false;
        // C2 reports readiness on all four lanes. A fixed host sleep also
        // penalizes fast programs and can overshoot by a Windows timer tick.
        const auto deadline=Clock::now()+std::chrono::milliseconds(250);
        for (int i=0;i<128 && Clock::now()<deadline;i++) {
            if (!bus({0xc2,0x61,code},reply)) return false;
            if ((word(reply)&0x80808080u)!=0x80808080u) continue;
#ifdef NCARD_EEVI_SCRATCH
            std::printf("Ready after %d USB polls\n",i+1);
#endif
            if (!op(0x70) || !bus({0xd0},reply)) return false;
            if ((reply[0]&0xc1)!=0xc0)
                std::fprintf(stderr,"NAND status %02X\n",reply[0]);
            return (reply[0]&0xc1)==0xc0;
        }
        return fail("NAND write readiness timeout.");
    }
    bool program(unsigned row,const Page& pattern) {
        if (!op(0x80) ||
            !bus({0xd1,0x55,0,0,uint8_t(row),uint8_t(row>>8),uint8_t(row>>16)},reply,5)) return false;
        for (unsigned i=0;i<2048;i+=512) {
            uint8_t frame[527]={0xd3};
            frame[7]=pattern[i];
            put(frame+8,512);
            frame[12]=8;
            frame[14]=4;
            std::memcpy(frame+15,pattern.data()+i+1,511);
            frame[526]=255;
            if (!request(0x15,frame,sizeof frame,reply,1) || reply[0]!=1) return false;
        }
        for (unsigned i=2048;i<2112;i+=4)
            if (!bus({0xd1,0x44,pattern[i],pattern[i+1],pattern[i+2],pattern[i+3]},reply)) return false;
        return finish(0x10);
    }
    bool erase(unsigned row) {
        return op(0x60) &&
            bus({0xd1,0x53,uint8_t(row),uint8_t(row>>8),uint8_t(row>>16)},reply,3) && finish(0xd0);
    }
