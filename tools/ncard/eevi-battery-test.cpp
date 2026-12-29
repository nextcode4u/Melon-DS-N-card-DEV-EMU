// SPDX-License-Identifier: GPL-3.0-or-later
// Offline fixtures only. The test runner supplies a private working directory.
#include "eevi-battery.h"
#include <cassert>

int main() {
    using Test=melonDS::NDSCart::EeviBattery;
    auto data=std::make_unique<Test::Image>();
    std::filesystem::create_directory("BATT000");
    auto save=[&](const char* path,size_t size) {
        std::ofstream f(path,std::ios::binary);
        assert(f.write(reinterpret_cast<char*>(data->data()),size));
    };
    const char* a="BATT000/RAM0.BIN";
    const char* b="BATT000/RAM1.BIN";
    save(a,data->size());
    save(b,data->size());
    assert(Test::compare(*data,"BATT000")==2);
    data->back()=0x81;
    save(a,data->size());
    assert(Test::compare(*data,"BATT000")==2);
    save(b,data->size()-1);
    assert(Test::compare(*data,"BATT000")==2);
    save(b,data->size());
    assert(Test::compare(*data,"BATT000")==0);
    data->back()=0;
    assert(Test::compare(*data,"BATT000")==1);
    data->front()=0x80;
    assert(Test::compare(*data,"BATT000")==1);
    puts("PASS uniform, mismatched, truncated and stable baselines, partial and uniform loss");
}
