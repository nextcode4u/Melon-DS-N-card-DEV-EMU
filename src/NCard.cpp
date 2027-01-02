// SPDX-License-Identifier: GPL-3.0-or-later
#include "NCard.h"
#include "NCardEevi.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <charconv>
#ifndef _WIN32
#include <sys/file.h>
#else
#include <share.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#endif

namespace melonDS::NDSCart
{
namespace
{
using Byte = uint8_t;
constexpr uint32_t SaveKey = 0x80000000;
uint32_t le(const Byte *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }
uint32_t be(const Byte *p) { return p[3] | (p[2] << 8) | (p[1] << 16) | (uint32_t(p[0]) << 24); }
void put(Byte *p, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        p[i] = v >> (8 * i);
}
uint32_t hash(const Byte *p, unsigned n, uint32_t h = 2166136261u)
{
    while (n--)
        h = (h ^ *p++) * 16777619u;
    return h;
}
#ifdef _WIN32
#define NC_SEEK _fseeki64
#define NC_TELL _ftelli64
#else
#define NC_SEEK fseeko
#define NC_TELL ftello
#endif
} // namespace

#include "NCardRetail.inc"

std::unique_ptr<NCard> NCard::FromEnv()
{
    const char *path = std::getenv("MELONDS_NCARD");
    if (!path || !*path)
        return {};
    const char *id = std::getenv("MELONDS_NCARD_ID");
    auto dev = Open(path, id ? std::strtoul(id, nullptr, 0) : 0, std::getenv("MELONDS_NCARD_STATE"));
    if (!dev)
        std::fprintf(stderr, "NCard: invalid NAND, ID or state. Virtual device unavailable.\n");
    return dev;
}
std::unique_ptr<NCard> NCard::Open(const char *image, uint32_t id, const char *journal)
{
    auto dev = std::unique_ptr<NCard>(new NCard);
    if (!image) return {};
#ifdef NCARD_EEVI_SERVICE
    bool physical=!std::strncmp(image,"eeviwrite:",10);
    bool service=physical || !std::strncmp(image,"eevisave:",9);
    const unsigned prefix=physical?10:9;
#else
    constexpr bool service=false;
    constexpr unsigned prefix=9;
#endif
    if (service || !std::strncmp(image,"eevicart:",9)) {
        if (!image[prefix] || (journal && *journal)) {
            std::fprintf(stderr,"EeviCart requires an explicit port without an overlay journal.\n");
            return {};
        }
        dev->reader=std::make_unique<EeviReader>();
        if (!dev->reader->openPort(image+prefix) || !dev->reader->probe()) return {};
        if (id && id!=dev->reader->id) return {};
        id=dev->reader->id;
        dev->pages=dev->reader->pages;
    } else {
        FILE *f = dev->base = std::fopen(image, "rb");
        if (!f || NC_SEEK(f, 0, SEEK_END)) return {};
        auto size = NC_TELL(f);
        if (size <= 0 || size % Record || size / Record > 1048576) return {};
        dev->pages = size / Record;
        if (!id) {
            for (unsigned n = 0; n < 5; n++)
                if (dev->pages == (65536u << n))
                    id = 0x950000ecu | (unsigned("\xf1\xda\xdc\xd3\xd5"[n] & 255) << 8);
        }
        if (dev->pages != EeviReader::pageCount(id)) return {};
    }
    dev->chip = id;
    if (const char *profile=std::getenv("MELONDS_NCARD_MODEL");
        profile && *profile && std::strcmp(profile,"auto")) {
        if (dev->reader) {
            std::fprintf(stderr,"NCard: model overrides require virtual media.\n");
            return {};
        }
        if (!std::strcmp(profile,"generic")) dev->model=Model::Generic;
        else if (!std::strcmp(profile,"linker")) dev->model=Model::Linker;
        else if (!std::strcmp(profile,"sunny")) dev->model=Model::Sunny;
        else {
            std::fprintf(stderr,"NCard: expected auto, generic, linker or sunny.\n");
            return {};
        }
        std::fprintf(stderr,"NCard: virtual model %s, NAND ID %08x\n",profile,id);
    }
    auto parameter = [](const char *key, uint32_t& value, uint32_t maximum) {
        const char *arg = std::getenv(key);
        if (!arg || !*arg) return true;
        const char *end = arg + std::strlen(arg);
        auto r = std::from_chars(arg, end, value);
        if (r.ec == std::errc{} && r.ptr == end && value <= maximum) return true;
        std::fprintf(stderr, "NCard: invalid %s\n", key);
        return false;
    };
    if (!parameter("MELONDS_NCARD_WEAR_LIMIT", dev->wearLimit, UINT32_MAX) ||
        !parameter("MELONDS_NCARD_CUT_PERCENT", dev->cutPercent, 99)) return {};
    if (!dev->ConfigureTiming()) return {};
    dev->block = nrio_nand_pages(id);
    if (!parameter("MELONDS_NCARD_BAD_BLOCK", dev->badBlock, dev->pages / dev->block - 1) ||
        !parameter("MELONDS_NCARD_WEAK_PAGE", dev->weakPage, dev->pages - 1)) return {};
    // One bit on every Nth raw page fetch. Never change the media or ECC.
    if (const char* spec = std::getenv("MELONDS_NCARD_READ_FAULT"); spec && *spec)
    {
        const char* end = spec + std::strlen(spec);
        auto field = [&](uint32_t& value, bool last) {
            auto r = std::from_chars(spec, end, value);
            spec = r.ptr;
            if (r.ec != std::errc{}) return false;
            return last ? spec == end : spec != end && *spec++ == ':';
        };
        if (dev->reader || !field(dev->faultRow, false) || dev->faultRow >= dev->pages ||
            !field(dev->faultBit, false) || dev->faultBit >= Main * 8 ||
            !field(dev->faultPeriod, true) || !dev->faultPeriod)
        {
            std::fprintf(stderr,"NCard: READ_FAULT requires a virtual cart and page:bit:period\n");
            return {};
        }
    }
    dev->trace = std::getenv("MELONDS_NCARD_TRACE") != nullptr;
    if (const char *n = std::getenv("MELONDS_NCARD_FAIL_PROGRAM"))
        dev->failProgram = std::strtoul(n, nullptr, 0);
    if (const char *n = std::getenv("MELONDS_NCARD_FAIL_ERASE"))
        dev->failErase = std::strtoul(n, nullptr, 0);
    dev->save.fill(0xff);
#ifdef NCARD_EEVI_SERVICE
    if (service && (dev->cutPercent || dev->wearLimit || dev->failProgram || dev->failErase ||
        dev->weakPage!=~0u || dev->badBlock!=~0u || !dev->reader->beginService(dev->save,physical))) return {};
#endif
    if (journal && *journal && !dev->MountLog(journal))
        return {};
    dev->Reset();
    std::fprintf(stderr, "NCard: attached ID %08x, %u pages, %u pages/block, %s\n", id, dev->pages,
                 dev->block, dev->log ? "persistent overlay" :
#ifdef NCARD_EEVI_SERVICE
                 physical ? "PHYSICAL NAND + SRAM" :
#endif
                 "RAM only");
    return dev;
}

NCard::~NCard()
{
    if (base || reader) CancelPending();
    if (log)
        std::fclose(log);
    if (base)
        std::fclose(base);
    if (Commands)
        std::fprintf(
            stderr, "NCard: commands=%llu program=%llu erase=%llu mapped=%llu save=%llu unknown=%llu\n",
            (unsigned long long)Commands, (unsigned long long)Programs, (unsigned long long)Erases,
            (unsigned long long)Mapped, (unsigned long long)SaveWrites, (unsigned long long)Unknown);
}
void NCard::Reset()
{
    setup = Setup::Idle;
    handoff = false;
    CancelPending();
    sequence.fill(0);
    faultCount = 0;
    faultActive = false;
    cached = row = ~0u;
    col = map = pending = 0;
    retail={};
    selected = window = failed = wel = false;
    saveSize = Save;
    spiOp = 0;
    stripeAddr = Save;
    mode = Mode::Idle;
}
const NCard::Page *NCard::Load(uint32_t page)
{
    if (page >= pages || ioError)
        return nullptr;
    auto it = overlay.find(page);
    if (it != overlay.end())
        return &it->second;
    if (page != cached)
    {
        if (erased.count(page / block))
            cache.fill(255);
        else if (reader ? !reader->readPage(page,cache.data()) :
                 (NC_SEEK(base, int64_t(page) * Record, SEEK_SET) ||
                  std::fread(cache.data(), 1, Record, base) != Record))
        {
            ioError = true;
            return nullptr;
        }
        cached = page;
    }
    return &cache;
}
bool NCard::Read(uint32_t addr, Byte *out, unsigned n)
{
    if (uint64_t(addr) + n > uint64_t(pages) * Main)
        return false;
    while (n)
    {
        auto page = Load(addr / Main);
        if (!page)
            return false;
        unsigned take = std::min(n, Main - addr % Main);
        std::memcpy(out, page->data() + addr % Main, take);
        addr += take;
        out += take;
        n -= take;
    }
    return true;
}

bool NCard::Identify()
{
    if (!base) return false; // Live media cannot back a persistent checkpoint.
    if (identified) return true;
    if (NC_SEEK(base, 0, SEEK_SET))
        return false;
    std::array<Byte, 65536> buf;
    uint32_t sum = 2166136261u;
    for (uint64_t left = uint64_t(pages) * Record; left;)
    {
        unsigned n = std::min<uint64_t>(left, buf.size());
        if (std::fread(buf.data(), 1, n, base) != n)
            return false;
        sum = hash(buf.data(), n, sum);
        left -= n;
    }
    baseSum = sum;
    identified = true;
    return true;
}

uint32_t NCard::Wear(unsigned page) const
{
    auto it = erased.find(page / block);
    return it == erased.end() ? 0 : it->second;
}

// A zero-length record erases one block. Other records replace a page
// or update a range of SRAM. Require a matching base and complete records.
bool NCard::MountLog(const char *path)
{
    Byte hdr[16] = {'N', 'C', 'D', '1'};
    put(hdr + 4, chip);
    put(hdr + 8, pages);
    std::array<Byte, 65536> buf;
    if (!Identify()) return false;
    original = path;
    branch = path;
    put(hdr + 12, baseSum);
#ifdef _WIN32
    int fd = _sopen(path, _O_BINARY | _O_RDWR, _SH_DENYRW);
    bool fresh = fd < 0 && errno == ENOENT;
    if (fresh)
        fd = _sopen(path, _O_BINARY | _O_RDWR | _O_CREAT | _O_EXCL, _SH_DENYRW, _S_IREAD | _S_IWRITE);
    if (fd < 0) return false;
    log = _fdopen(fd, "r+b");
    if (!log) _close(fd);
#else
    log = std::fopen(path, "r+b");
    bool fresh = !log && errno == ENOENT;
    if (fresh)
        log = std::fopen(path, "w+bx");
#endif
    if (!log)
        return false;
#ifndef _WIN32
    if (flock(fileno(log), LOCK_EX | LOCK_NB))
        return false;
#endif
    if (fresh)
        return std::fwrite(hdr, 1, 16, log) == 16 && !std::fflush(log);
    if (std::fread(buf.data(), 1, 16, log) != 16 || std::memcmp(hdr, buf.data(), 16))
        return false;
    for (;;)
    {
        Byte rec[12];
        size_t got = std::fread(rec, 1, 12, log);
        if (!got && std::feof(log))
            break;
        if (got != 12)
            return false;
        uint32_t key = le(rec), n = le(rec + 4);
        if (key & SaveKey)
        {
            if (!n || n > Record || (key ^ SaveKey) > Save - n)
                return false;
        }
        else if (validRetailKey(key)) { if (n!=Record) return false; }
        else if (key >= pages || (n ? n != Record : key % block != 0))
            return false;
        if (std::fread(buf.data(), 1, n, log) != n || le(rec + 8) != hash(buf.data(), n, hash(rec, 8)))
            return false;
        Mutation(key, buf.data(), n);
    }
    return NC_SEEK(log, 0, SEEK_END) == 0;
}
void NCard::Mutation(uint32_t key, const Byte *p, unsigned n)
{
    if (key & SaveKey)
        std::memcpy(save.data() + (key ^ SaveKey), p, n);
    else if (n)
        std::memcpy(overlay[key].data(), p, n);
    else
    {
        auto& cycles = erased[key / block];
        if (cycles != UINT32_MAX) ++cycles;
        for (unsigned i = 0; i < block; i++)
            overlay.erase(key + i);
    }
    cached = ~0u;
}
bool NCard::RecordChange(uint32_t key, const Byte *p, unsigned n)
{
    if (ioError)
        return false;
    if (log)
    {
        Byte hdr[12];
        put(hdr, key);
        put(hdr + 4, n);
        put(hdr + 8, hash(p, n, hash(hdr, 8)));
        if (std::fwrite(hdr, 1, 12, log) != 12 || (n && std::fwrite(p, 1, n, log) != n) ||
            std::fflush(log))
        {
            ioError = true;
            return false;
        }
    }
    return true;
}

bool NCard::Append(uint32_t key, const Byte *p, unsigned n)
{
#ifdef NCARD_EEVI_SERVICE
    if (reader && reader->writable && (key&SaveKey)) {
        if (ioError || !reader->writeSave(save,key^SaveKey,p,n)) {
            ioError=true;
            return false;
        }
    }
#endif
    if (!RecordChange(key, p, n)) return false;
    Mutation(key, p, n);
    return true;
}

void NCard::TraceFault(const char *operation)
{
    std::fprintf(stderr, "NCard: injected %s failure, row %x\n", operation, row);
}
// A timed confirm latches one complete program page (including spare)
// or one aligned erase block. The image and journal stay unchanged until
// completion. An interrupted operation retains its prior contents.
void NCard::Queue(Pending kind)
{
    destination = kind == Pending::Erase ? row - row % block : row;
    if (kind == Pending::Program) queued = staged;
    operation = kind;
    failed = false;
    if (!timedWrite) Advance(readyAt);
}

void NCard::Advance(uint64_t now)
{
    if (operation == Pending::None || now < readyAt) return;
    const bool program = operation == Pending::Program;
    operation = Pending::None;
#ifdef NCARD_EEVI_SERVICE
    if (reader && reader->writable) {
        cached=~0u;
        failed=ioError || !reader->commit(destination,program ? &queued : nullptr);
        if (failed) ioError=true;
    } else
#endif
#ifdef NCARD_EEVI_SCRATCH
    if (reader && scratchRow!=~0u) {
        // Never hide physical write failures behind a successful RAM overlay.
        cached=~0u;
        failed=ioError || !CommitScratch(destination, program ? &queued : nullptr);
        if (failed) ioError=true;
    } else
#endif
    {
        failed = !Append(destination, program ? queued.data() : nullptr, program ? Record : 0);
    }
    if (!failed)
    {
        if (program) ++Programs;
        else ++Erases;
    }
}

void NCard::CancelPending()
{
    if (operation != Pending::None)
    {
        bool program = operation == Pending::Program;
        if (trace) std::fprintf(stderr,"NCard: interrupted %s row=%x, prefix=%u%%\n",
                                program ? "program" : "erase", destination, cutPercent);
        // Opt-in stress model. A torn program leaves the old spare/ECC;
        // a torn erase clears only the leading pages including their spare.
        if (cutPercent && program)
        {
            if (const Page* old = Load(destination))
            {
                Page partial = *old;
                std::copy_n(queued.begin(), Main * cutPercent / 100, partial.begin());
                Append(destination, partial.data(), Record);
            }
        }
        else if (cutPercent)
        {
            Page blank;
            blank.fill(255);
            unsigned limit = (block * cutPercent + 99) / 100;
            for (unsigned i=0; i<limit; ++i)
                if (!Append(destination + i, blank.data(), Record)) break;
        }
    }
    operation = Pending::None;
    readyAt = 0;
    timedWrite = false;
}

void NCard::Unhandled(const Byte* cmd, unsigned length, const char* reason)
{
    ++Unknown;
    if (!trace || (Unknown>16 && (Unknown & (Unknown-1)))) return;
    // Avoid logging save payloads. Include only control bytes and state.
    std::fprintf(stderr,"NCard: unhandled %02x sub=%02x len=%u reason=%s chip=%08x addr=%08x "
                        "map=%06x pending=%06x row=%x col=%x mode=%u command=%llu count=%llu\n",
                 cmd[0],cmd[1],length,reason,chip,cmd[0]==0xb7 ? be(cmd+1) : 0u,
                 map,pending,row,col,unsigned(mode),
                 (unsigned long long)Commands,(unsigned long long)Unknown);
}

void NCard::LogActivity(unsigned frame) const noexcept
{
    std::fprintf(stderr,"NCard: activity %u map=%06x commands=%llu mapped=%llu writes=%llu "
                        "unknown=%llu early=%llu\n",frame,map,(unsigned long long)Commands,
                 (unsigned long long)Mapped,(unsigned long long)SaveWrites,
                 (unsigned long long)Unknown,(unsigned long long)EarlyCommands);
}

void NCard::Nand(const Byte *cmd)
{
    const uint32_t param = le(cmd + 2);
    switch (cmd[1])
    {
    case 0x51:
        return; // ID address
    case 0x55:
        row = (param >> 16) | (unsigned(cmd[6]) << 16);
        col = param & 0xffff;
        selected = row < pages && col < Record;
        return;
    case 0x52:
        col = param;
        return;
    case 0x53:
        row = param;
        selected = row < pages;
        return;
    case 0x44:
        if (mode == Mode::Program && selected && col <= Record - 4)
        {
            std::memcpy(staged.data() + col, cmd + 2, 4);
            col += 4;
        }
        else
            failed = true;
        return;
    case 0x61:
        break;
    default:
        Unhandled(cmd, 0, "nand-op");
        return;
    }
    switch (cmd[2])
    {
    case 0x90:
        mode = Mode::Id;
        break;
    case 0xff:
        CancelPending();
        selected = failed = false;
        mode = Mode::Idle;
        break;
    case 0x00:
        selected = false;
        mode = Mode::Read;
        break;
    case 0x30:
        if (mode == Mode::Read)
        {
            faultActive = selected && row == faultRow && ++faultCount == faultPeriod;
            if (faultActive) faultCount = 0;
            mode = Mode::Data;
        }
        break;
    case 0x05:
        mode = Mode::Column;
        break;
    case 0xe0:
        if (mode == Mode::Column)
            mode = Mode::Data;
        break;
    case 0x70:
        mode = Mode::Status;
        break;
    case 0x60:
        selected = failed = false;
        mode = Mode::Erase;
        break;
    case 0xd0:
        if (mode == Mode::Erase && selected && ++eraseAttempts == failErase)
        {
            TraceFault("erase");
            failed = true;
        }
        else if (mode == Mode::Erase && selected && row / block == badBlock)
        {
            TraceFault("bad block erase");
            failed = true;
        }
        else if (mode == Mode::Erase && selected && wearLimit && Wear(row) >= wearLimit)
        {
            TraceFault("wear limit on erase");
            failed = true;
        }
        else if (mode != Mode::Erase || !selected)
            failed = true;
        else
            Queue(Pending::Erase);
        mode = Mode::Status;
        selected = false;
        break;
    case 0x80:
        selected = failed = false;
        mode = Mode::Program;
        staged.fill(255);
        break;
    case 0x10:
    {
        const Page *old = Load(row);
        if (mode != Mode::Program || !selected || failed || !old)
            failed = true;
        else if (row / block == badBlock)
        {
            TraceFault("bad block program");
            failed = true;
        }
        else if (++programAttempts == failProgram)
        {
            TraceFault("program");
            failed = true;
        }
        else
        {
            // Miss one requested 1->0 transition with a successful status.
            // Preserve previously cleared bits and the guest's original ECC.
            if (row == weakPage)
            {
                for (unsigned i = 0; i < Main; ++i)
                {
                    unsigned changes = (*old)[i] & ~staged[i];
                    if (!changes) continue;
                    staged[i] |= Byte(changes & -changes);
                    TraceFault("silent program");
                    break;
                }
            }
            for (unsigned i = 0; i < Record; i++)
                staged[i] &= (*old)[i];
            Queue(Pending::Program);
        }
        mode = Mode::Status;
        selected = false;
        break;
    }
    default:
        Unhandled(cmd, 0, "nand-command");
        mode = Mode::Idle;
        failed = true;
    }
}
bool NCard::MapRead(uint32_t a, Byte *out, unsigned n)
{
    // The DS-Linker uses a linear table lookup even beyond the normal
    // 16384 entries. This is a cartridge read, not a valid launch map.
    const bool linear = linkerModel();
    const uint64_t limit = linear ? 0x100000000ULL : 0x10000000ULL;
    if (!map || uint64_t(a)+n > limit)
        return false;
    while (n)
    {
        Byte raw[4];
        if (!Read(map + (a >> 14) * 4, raw, 4))
            return false;
        unsigned at = le(raw);
        // The table word supplies physical address bits 30..14. Erased
        // entries select the final chunk and zero entries select the first.
        if (linear) at &= 0x7fffc000;
        else if (!at || at % 0x4000 || at >= pages * Main)
            return false;
        unsigned take = std::min(n, 0x4000 - (a & 0x3fff));
        if (!Read(at + (a & 0x3fff), out, take))
            return false;
        n -= take;
        a += take;
        out += take;
    }
    ++Mapped;
    return true;
}

// Plain header window measured on DS Linker and ExpressCard. Keep the
// unobserved halves of the 0x80-byte spare windows open bus.
void NCard::HeaderRead(uint32_t start, Byte* data, unsigned n)
{
    std::memset(data, 255, n);
    auto page = Load(0);
    if (!page) return;
    for (unsigned i=0; i<n; ++i) {
        uint64_t a = uint64_t(start) + i;
        if (a < 0x400) data[i]=(*page)[0x400+a];
        else if (a < 0xc00) {
            unsigned k=a%128;
            if (k<64 && (a<0x800 || k>=32)) data[i]=(*page)[Main+k];
        } else if (a < 0x1000) data[i]=(*page)[a-0xc00];
        else if (a>=0x8800 && a<0x8840) {
            if (auto stub=Load(1)) data[i]=(*stub)[Main+a-0x8800];
        }
    }
}

// A deterministic sweep through 101 percentiles. Hold both tails at
// their measured bounds and interpolate only within the observed band.
// A fixed profile has identical low, median and high values.
uint32_t NCard::Timing::Sample(uint64_t index) const
{
    if (low == high) return median;
    unsigned p = (50 + 37 * (index % 101)) % 101;
    if (p <= 10) return low;
    if (p >= 90) return high;
    const uint32_t begin = p < 50 ? low : median;
    const uint32_t end = p < 50 ? median : high;
    return begin + (uint64_t(end - begin) * (p < 50 ? p - 10 : p - 50) + 20) / 40;
}

bool NCard::ConfigureTiming()
{
    const char* option = std::getenv("MELONDS_NCARD_TIMING");
    if (!option || !*option || !std::strcmp(option, "auto"))
    {
        // NCardSuite 10 on DSi, 128 reads per speed, 512 programs and
        // 10 erases. Entries are P10, median and P90 in system ticks.
        if (linkerModel())
        {
            latency[0] = {578, 994, 1514};
            latency[1] = {6090, 14202, 40098};
            latency[2] = {5466, 40616, 40618};
            latency[3] = {517, 1101, 1539};
            return true;
        }
        else if (sunnyModel())
        {
            // NAND estimates, not cart measurements.
            latency[0] = {2011, 2011, 2011};
            latency[1] = {26812, 26812, 26812};
            latency[2] = {50271, 50271, 50271};
        }
    }
    else if (std::strcmp(option, "off"))
    {
        const char* end = option + std::strlen(option);
        auto number = [&](uint32_t& value) {
            auto r = std::from_chars(option, end, value);
            option = r.ptr;
            return r.ec == std::errc{};
        };
        auto consume = [&](char c) {
            if (option == end || *option != c) return false;
            ++option;
            return true;
        };
        auto field = [&](Timing& t) {
            if (!number(t.low)) return false;
            t.median = t.high = t.low;
            if (!consume(':')) return true;
            return number(t.median) && consume(':') && number(t.high)
                && t.low <= t.median && t.median <= t.high;
        };
        // Keep the three-field interface. A slash splits fast/slow reads.
        bool valid = field(latency[0]);
        bool split = consume('/');
        if (!valid || (split && !field(latency[3])) || !consume(',') ||
            !field(latency[1]) || !consume(',') || !field(latency[2]) || option != end)
        {
            std::fprintf(stderr, "NCard: expected auto, off or read[/slow],program,erase "
                                 "in ticks or low:median:high triples\n");
            return false;
        }
        if (split) return true;
    }
    latency[3] = latency[0];
    return true;
}

int NCard::StartTimed(const Byte* cmd,Byte* data,unsigned n,uint64_t now,uint32_t control)
{
    // The physical command occupies eight bytes. The DS controller adds
    // read gaps before the first reply byte, already scheduled by melonDS.
    const uint64_t clock = (control & (1u<<27)) ? 8 : 5;
    const unsigned gaps = (control & (1u<<30)) ? 0 :
        (control & 0x1fff) + (n ? ((control>>16)&63) : 0);
    const uint64_t issue = now + 8*clock;
    const uint64_t sample = issue + gaps*clock;
    const bool nandCommand = cmd[0]==0xd1 && cmd[1]==0x61;
    const bool reset = nandCommand && cmd[2]==0xff;
    const bool status = nandCommand && cmd[2]==0x70;
    const bool poll = cmd[0]==0xc2 || (cmd[0]==0xd0 && mode==Mode::Status);
    Advance(poll ? sample : issue);
    if (reset) CancelPending();
    if (sample<readyAt && poll)
    {
        ++Commands;
        ++BusyPolls;
        std::memset(data,cmd[0]==0xc2 ? 0 : 0x80,n);
        return 0;
    }
    if (issue<readyAt && !poll && !status && (cmd[0]==0xd1 || cmd[0]==0xd0 || cmd[0]==0xd3))
    {
        ++Commands;
        ++EarlyCommands;
        if (trace && EarlyCommands<=8)
            std::fprintf(stderr,"NCard: early NAND command %02x at %llu ready %llu\n",
                cmd[0],(unsigned long long)issue,(unsigned long long)readyAt);
        if (cmd[0]==0xd3) { selected=false; failed=true; return 1; }
        std::memset(data,0xff,n);
        return 0;
    }
    int op = -1;
    if (nandCommand && selected)
    {
        if (cmd[2]==0x30 && mode==Mode::Read) op=0;
        if (cmd[2]==0x10 && mode==Mode::Program) op=1;
        if (cmd[2]==0xd0 && mode==Mode::Erase) op=2;
    }
    if (op>=0)
    {
        unsigned slot = op == 0 && clock == 8 ? 3 : op;
        uint32_t delay = latency[slot].Sample(sequence[slot]++);
        readyAt=issue+delay;
        timedWrite = op != 0 && delay != 0;
        ++counts[op];
        if (trace && (counts[op]<=3 || counts[op]%1024==0))
            std::fprintf(stderr,"NCard: NAND %s row=%x issue=%llu ready=%llu ticks=%u polls=%llu early=%llu\n",
                op==0?"read":op==1?"program":"erase",row,(unsigned long long)issue,
                (unsigned long long)readyAt,delay,(unsigned long long)BusyPolls,(unsigned long long)EarlyCommands);
    }
    int dir=Start(cmd,data,n);
    timedWrite=false;
    return dir;
}

int NCard::Start(const Byte *cmd, Byte *data, unsigned n)
{
    ++Commands;
    const uint32_t addr = be(cmd + 1);
    if (cmd[0] != 0x7e)
        stripeAddr = Save;
    if (trace && (Commands <= 48 || !(Commands % 10000) || cmd[0] == 0xc1))
        std::fprintf(stderr, "NCard: #%llu %02x %08x len=%u row=%x col=%x\n",
                     (unsigned long long)Commands, cmd[0], addr, n, row, col);
    if (retail.slot) {
        int result=RetailStart(cmd,data,n);
        if(result>=0)return result;
    }
    if (cmd[0] != 0xc1 && cmd[0] != 0x66)
        setup = Setup::Idle;
    switch (cmd[0])
    {
    case 0xd1:
        Nand(cmd);
        break;
    case 0xd0:
        if (mode == Mode::Id && n == 4)
            put(data, chip);
        else if (mode == Mode::Status)
            std::memset(data, failed || ioError ? 0xc1 : 0xc0, n);
        else if (mode == Mode::Data && selected && col <= Record && n <= Record - col)
        {
            if (auto page = Load(row))
            {
                std::memcpy(data, page->data() + col, n);
                unsigned offset = faultBit / 8 - col;
                if (faultActive && row == faultRow && offset < n)
                    data[offset] ^= 1u << (faultBit % 8);
            }
            col += n;
        }
        else
            Unhandled(cmd, n, "read-state");
        return 0;
    case 0xc2:
        std::memset(data, 0x80, n);
        return 0;
    case 0xd3:
        return 1;
    case 0xc1:
        if (setup == Setup::Probe && addr == 0x0d210000)
            setup = Setup::Mode;
        else if (setup == Setup::Mode && addr == 0x0fb00000)
            setup = Setup::Board;
        else
        {
            if (setup == Setup::Board && (addr == 0x10830000 || addr == 0x10430000))
            {
                // A warm return from safe mode retains its explicit C1 map.
                if (!map) map = 0x8000;
                if (trace) std::fprintf(stderr,"NCard: board %08x active map %08x\n",addr,map);
            }
            setup = Setup::Idle;
        }
        switch (addr >> 24)
        {
        case 7:
            pending = 0;
            break;
        case 8:
            pending = addr & 0xffffff;
            // MapProbe9 on 2555D5EC returned the same low data at these
            // shifted selections. Limit aliases to these offsets on the Linker model.
            if (linkerModel() && pending>=0x300000)
            {
                switch (pending-0x300000)
                {
                case 4: case 32: case 256: case 2048: case 4096: case 8192: case 16384:
                    pending=0x300000;
                    break;
                }
            }
            break;
        case 9:
            if (pending && !(pending % 0x4000))
            {
                // Stock uDisk moves DTCM again when handing off to xmenu.dat.
                handoff = (map == 0x8000 && pending == 0x40000) ||
                          (map == 0x40000 && pending == 0x200000);
                map = pending;
                SelectRetail();
            }
            break;
        case 0xd:
            window = addr == 0x0d000000;
            break;
        case 0xc:
            saveSize = addr == 0x0c000000 ? 512 : addr == 0x0c200000 ? 65536 : Save;
            break;
        case 0xb:
        case 0xf:
        case 0x10:
            break;
        default:
            Unhandled(cmd, n, "selector");
        }
        break;
    case 0x00:
        if (window && addr >= 0x08000000 && addr < 0x08080000)
        {
            for (unsigned i = 0; i < n; i++)
                data[i] = (i & 1) ? 255 : save[((addr + i) >> 1) % Save];
        }
        else HeaderRead(addr,data,n);
        return 0;
    case 0x87:
        if (window && addr >= 0x08000000 && addr < 0x08080000)
        {
            stripeAddr = (addr - 0x08000000) / 2;
            Append(SaveKey + stripeAddr, cmd + 6, 1);
        }
        break;
    case 0x7e:
        return 1;
    case 0xd2: // Stage 2 probes the word immediately before the secondary map.
        if (!Read(addr, data, n))
            std::memset(data, 255, n);
        return 0;
    case 0xb8:
        if (n == 4)
            put(data, 0x00000fc2);
        return 0;
    case 0xb7:
        if (!map)
            return -1;
        if (trace && (Mapped < 8 || !(Mapped % 1024)))
            std::fprintf(stderr, "NCard: B7 %08x length %u slot %x\n", addr, n, map);
        if (!MapRead(addr, data, n))
        {
            Unhandled(cmd, n, "map-read");
            std::memset(data, 255, n);
        }
        return 0;
    case 0x66:
        setup = Setup::Probe;
        break;
    case 0x86:
        handoff = false;
        break;
    default:
        Unhandled(cmd,n,"opcode");
        return -1;
    }
    if (n == 4)
        put(data, 0xffffff00);
    return 0;
}
void NCard::Finish(const Byte *cmd, const Byte *data, unsigned n)
{
    if (cmd[0]==0x81 && retail.slot) {
        if(retail.enabled && retail.address && n<=Main-retail.used) {
            std::memcpy(retail.buffer.data()+retail.used,data,n);
            retail.used+=n;
        }
        return;
    }
    if (cmd[0] == 0xd3)
    {
        if (mode != Mode::Program || !selected || n != 512 || col > Main - 512)
        {
            failed = true;
            return;
        }
        staged[col] = cmd[7];
        std::memcpy(staged.data() + col + 1, data, 511);
        col += 512;
    }
    else if (cmd[0] == 0x7e && window && n == 512 && stripeAddr < Save - 1)
    {
        // 87 supplies the address and first byte. The following words
        // carry a byte only when tagged 7E. Short page and footer writes
        // leave the unused FIFO words zero, not extra zero-valued bytes.
        Byte stripe[127] = {cmd[2], cmd[6]};
        unsigned used = cmd[4] == 0x7e ? 2 : 1;
        for (unsigned i = 0; used == i + 2 && i < 125 && data[4 * i] == 0x7e; i++)
            stripe[used++] = data[i * 4 + 2];
        if (trace && used < 127)
            std::fprintf(stderr, "NCard: short SRAM %x length %u, next tag %02x\n", stripeAddr, used + 1,
                         used == 1 ? cmd[4] : data[(used - 2) * 4]);
        if (used <= Save - stripeAddr - 1 && Append(SaveKey + stripeAddr + 1, stripe, used))
            ++SaveWrites;
        stripeAddr = Save;
    }
}
NCard::Byte NCard::SPI(Byte v, unsigned pos, bool last)
{
    Byte out = 0xff;
    if (!pos)
    {
        spiOp = v;
        spiPos = 0;
        if (trace && v != 5 && v != 6 && (SaveWrites < 512 || v != 2))
            std::fprintf(stderr, "NCard: SPI %02x\n", unsigned(v));
        if (saveSize == Save && wel && (v == 0xc7 || v == 0x60))
        {
            Byte erasedPage[2048];
            std::memset(erasedPage, 255, sizeof erasedPage);
            for (unsigned i = 0; i < Save; i += sizeof erasedPage)
                if (!Append(SaveKey + i, erasedPage, sizeof erasedPage))
                    break;
            wel = false;
        }
        if (v == 6)
            wel = true;
        if (v == 4)
            wel = false;
        if (saveSize == 512 && (v == 0x0a || v == 0x0b))
        {
            spiPos = 1;
            spiOp = v - 8;
        }
    }
    else if (spiOp == 5)
        out = wel ? 2 : 0;
    else if (saveSize == Save && (spiOp == 0xd8 || spiOp == 0xdb || spiOp == 0x20))
    {
        if (pos <= 3)
            spiPos = (spiPos * 256 + v) % Save;
        if (pos == 3 && wel)
        {
            unsigned length = spiOp == 0xd8 ? 65536 : spiOp == 0x20 ? 4096 : 256;
            Byte erasedPage[2048];
            std::memset(erasedPage, 255, sizeof erasedPage);
            for (unsigned i = 0; i < length; i += sizeof erasedPage)
                if (!Append(SaveKey + (spiPos & ~(length - 1)) + i, erasedPage, std::min(length, 2048u)))
                    break;
            wel = false;
        }
    }
    else if (spiOp == 3 || spiOp == 2 || ((spiOp == 0x0a || spiOp == 0x0b) && saveSize == Save))
    {
        unsigned len = saveSize == 512 ? 1 : saveSize == 65536 ? 2 : 3;
        if (pos <= len)
            spiPos = (spiPos * 256 + v) % saveSize;
        else
        {
            if (spiOp == 0x0b && pos == 4)
                return 0;
            if (spiOp == 3 || spiOp == 0x0b)
                out = save[spiPos];
            else if (wel && Append(SaveKey + spiPos, &v, 1))
                ++SaveWrites;
            spiPos = (spiPos + 1) % saveSize;
        }
        if (last && spiOp != 3 && spiOp != 0x0b)
            wel = false;
    }
    return out;
}
#include "NCardSnapshot.inc"
} // namespace melonDS::NDSCart
