// SPDX-License-Identifier: GPL-3.0-or-later
// Included only by the service build. This mode never starts a guest.
#pragma once
#include "NCardEevi.h"
#include <fstream>

namespace melonDS::NDSCart {
struct EeviBattery {
    using Image=EeviReader::SaveImage;
    static bool load(const std::filesystem::path& name, Image& data) {
        std::ifstream in(name,std::ios::binary);
        return in.read(reinterpret_cast<char*>(data.data()),data.size()) &&
               in.peek()==std::ifstream::traits_type::eof() && !in.bad();
    }
    static bool uniform(const Image& data) {
        return std::all_of(data.begin(),data.end(),[&](auto b){return b==data.front();});
    }
    static int compare(const Image& data,const std::filesystem::path& folder) {
        auto baseline=std::make_unique<Image>(),other=std::make_unique<Image>();
        if (!load(folder/"RAM0.BIN",*baseline) || !load(folder/"RAM1.BIN",*other) ||
            *baseline!=*other || uniform(*baseline)) {
            std::fputs("Inconclusive. Need two matching, nonuniform baseline files.\n",stderr);
            return 2;
        }
        unsigned bytes=0,bits=0,first=0;
        for (unsigned i=0;i<data.size();++i) {
            unsigned diff=(*baseline)[i]^data[i];
            if (!diff) continue;
            if (!bytes) first=i;
            ++bytes;
            while (diff) { ++bits; diff&=diff-1; }
        }
        if (!bytes) {
            std::puts("PASS all 262144 bytes match. Only the tested interval is covered.");
            return 0;
        }
        std::printf("Changed %u byte%s, %u bit%s, first offset 0x%05X.\n",
                    bytes,bytes==1?"":"s",bits,bits==1?"":"s",first);
        if (uniform(data)) std::puts("Current data is uniform.");
        std::puts("Confirm the same cart was used without intervening writes.");
        return 1;
    }
    static int run(const char* port,const char* folder) {
        EeviReader r;
        auto data=std::make_unique<Image>();
        if (!r.openPort(port) || !r.probe() || !r.beginService(*data,false)) return 2;
        if (folder) return compare(*data,folder);
        auto repeat=std::make_unique<Image>();
        if (uniform(*data) || !r.sample(*repeat) || *data!=*repeat ||
            !r.persist("RAM0.BIN",data->data(),data->size()) ||
            !r.persist("RAM1.BIN",repeat->data(),repeat->size())) {
            std::fputs("Inconclusive. Could not verify a nonuniform baseline.\n",stderr);
            return 2;
        }
        std::printf("Verified baseline in %s. Disconnect power before timing the test.\n",r.backup.string().c_str());
        return 0;
    }
};
}
