// SPDX-License-Identifier: GPL-3.0-or-later
// Offline synthetic faults. The source journal must exist and is never written.
#include "../../src/NCard.h"
#include <algorithm>
#include <charconv>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <set>

namespace melonDS::NDSCart
{
struct FaultScenario
{
    static bool inject(NCard &cart, const std::string &kind, unsigned row, unsigned count, unsigned seed)
    {
        bool sram = kind == "decay" || kind == "dead";
        unsigned width = sram ? NCard::Save : kind == "spare" ? NCard::Spare : NCard::Main;
        if ((!sram && row >= cart.pages) || !count || count > width * 8 || count > 65536)
            return false;
        std::mt19937 rng(seed);
        std::set<unsigned> bits;
        // Floyd sampling draws exactly count distinct bits, even for a full page.
        for (unsigned i = width * 8 - count; i < width * 8; ++i)
            if (!bits.insert(rng() % (i + 1)).second)
                bits.insert(i);
        NCard::Page page{};
        if (!sram)
        {
            auto p = cart.Load(row);
            if (!p)
                return false;
            page = *p;
        }
        auto data = sram ? cart.save.data() : page.data() + (kind == "spare" ? NCard::Main : 0);
        if (kind == "dead")
            std::fill_n(data, width, 255);
        else
            for (unsigned bit : bits)
                data[bit / 8] ^= 1u << (bit % 8);
        if (sram)
        {
            for (unsigned i = 0; i < width; i += NCard::Main)
                if (!cart.RecordChange(0x80000000u + i, data + i, NCard::Main))
                    return false;
        }
        else if (!cart.RecordChange(row, page.data(), NCard::Record))
            return false;
        return true;
    }
    static unsigned pages(const NCard &cart) { return cart.pages; }
};
} // namespace melonDS::NDSCart

static bool number(const char *s, unsigned &out)
{
    int radix = 10;
    if (!std::strncmp(s, "0x", 2))
    {
        s += 2;
        radix = 16;
    }
    auto end = s + std::strlen(s);
    auto r = std::from_chars(s, end, out, radix);
    return r.ec == std::errc{} && r.ptr == end;
}
int main(int argc, char **argv)
{
    using namespace melonDS::NDSCart;
    namespace fs = std::filesystem;
    const std::string kind = argc > 2 ? argv[2] : "";
    unsigned row = 0, count = 1, seed = 0, id;
    if (!((kind == "dead" && argc == 3) ||
          (kind == "decay" && argc == 5 && number(argv[3], count) && number(argv[4], seed)) ||
          ((kind == "data" || kind == "spare") && argc == 6 && number(argv[3], row) &&
           number(argv[4], count) && number(argv[5], seed))) ||
        count == 0 ||
        count > (kind == "spare"  ? 512u
                 : kind == "data" ? 16384u
                                  : 65536u))
    {
        std::fprintf(stderr, "Usage: FaultLab CART dead | decay BITS SEED | data PAGE BITS SEED | spare "
                             "PAGE BITS SEED\n");
        return 2;
    }
    fs::path dir = argv[1], base = dir / "nand.bin", state = dir / "changes.ncs";
    std::string chip;
    std::ifstream(dir / "id.txt") >> chip;
    if (!number(chip.c_str(), id) || !id || !fs::is_regular_file(base) || !fs::is_regular_file(state))
        return 3;
    auto original = NCard::Open(base.string().c_str(), id, state.string().c_str());
    if (!original || row >= FaultScenario::pages(*original))
        return 4;
    auto fork = original->Restore(original->Snapshot());
    if (!fork)
        return 5;
    auto path = fork->Branch();
    if (!FaultScenario::inject(*fork, kind, row, count, seed))
    {
        std::fprintf(stderr, "Incomplete branch. Do not use %s\n", path.c_str());
        return 6;
    }
    fork.reset();
    if (!NCard::Open(base.string().c_str(), id, path.c_str()))
        return 7;
    std::printf("%s\n", path.c_str());
    return 0;
}
