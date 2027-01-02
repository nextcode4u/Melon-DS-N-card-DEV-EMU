// SPDX-License-Identifier: GPL-3.0-or-later
// Experimental DS Linker/N-Card Slot-1 bus. All modifications are private
// to the emulator. The interleaved input is always opened read-only.
#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace melonDS::NDSCart {
class EeviReader;
class NCard {
public:
    using Byte = uint8_t;
    static constexpr unsigned Main=2048, Spare=64, Record=Main+Spare, Save=262144;
    using Page=std::array<Byte,Record>;
    ~NCard();
    static std::unique_ptr<NCard> Open(const char* image, uint32_t id, const char* journal=nullptr);
    static std::unique_ptr<NCard> FromEnv();
    void Reset();
    static unsigned RetailSize(const char* code);
    bool HasRetailSave(const char* code) const;
    bool ImportRetail(const char* code,const Byte* src,unsigned length);
    bool ExportRetail(const char* code,Byte* dst,unsigned length) const;
    static constexpr unsigned MaxState = 256 * 1024 * 1024;
    std::vector<Byte> Snapshot();
    std::unique_ptr<NCard> Restore(const std::vector<Byte>& bytes);
    uint32_t Wear(unsigned page) const;
    std::string Branch() const { return branch; }
    // Advance independently of polling, including while the CPUs sleep.
    void Advance(uint64_t now);
    void LogActivity(unsigned frame) const noexcept;
    bool ReaderFailed() const noexcept { return reader && ioError; }
    bool InHandoff() const noexcept { return handoff; }

    // -1 delegates to the ordinary cartridge; 0 reads, 1 writes.
    // Cart bus clock in melonDS system ticks. Untimed host tools use Start.
    int StartTimed(const Byte* cmd, Byte* data, unsigned n, uint64_t now, uint32_t control);
    uint64_t BusyPolls = 0, EarlyCommands = 0;
    int Start(const Byte* cmd, Byte* data, unsigned n);
    void Finish(const Byte* cmd,const Byte* data,unsigned n);
    Byte SPI(Byte val,unsigned pos,bool last);
    bool Read(uint32_t addr,Byte* out,unsigned n);
    uint64_t Commands=0, Programs=0, Erases=0, Mapped=0, SaveWrites=0, Unknown=0;
private:
    friend struct NCardDrive;
#ifdef NCARD_EEVI_SCRATCH
    friend class EeviScratch;
    bool CommitScratch(uint32_t page,const Page* data);
    uint32_t scratchRow=~0u;
    bool scratchErase=false;
#endif
    friend struct FaultScenario; // Offline fault utility, never part of guest commands.
    enum class Mode { Idle, Id, Read, Data, Column, Program, Erase, Status };
    enum class Setup { Idle, Probe, Mode, Board };
    Setup setup=Setup::Idle;
    void HeaderRead(uint32_t address,Byte* data,unsigned n);
    bool handoff=false;
    uint64_t readyAt=0;
    enum class Pending { None, Program, Erase };
    Pending operation=Pending::None;
    uint32_t destination=0;
    Page queued{};
    bool timedWrite=false;
    void Queue(Pending kind);
    void CancelPending();
    struct Timing {
        uint32_t low=0, median=0, high=0;
        uint32_t Sample(uint64_t sequence) const;
    };
    // Fast read, program, erase, slow read.
    std::array<Timing,4> latency{};
    std::array<uint64_t,4> sequence{};
    std::array<uint64_t,3> counts{};
    // Virtual controller model is independent of the NAND identity.
    enum class Model : uint8_t { Auto, Generic, Linker, Sunny };
    Model model=Model::Auto;
    bool linkerModel() const {return model==Model::Linker || (model==Model::Auto && chip==0x2555d5ec);}
    bool sunnyModel() const {return model==Model::Sunny || (model==Model::Auto && chip==0x2514d3ec);}
    bool ConfigureTiming();
    Mode mode=Mode::Idle;
    // Base pages only in normal builds. The optional service build converts
    // completed operations into bounded writes with readback.
    std::unique_ptr<EeviReader> reader;
    FILE *base=nullptr,*log=nullptr;
    std::unordered_map<uint32_t,Page> overlay;
    std::unordered_map<uint32_t,uint32_t> erased;
    // Optional fault fixture, in zero-based physical units. Never modifies the base.
    uint32_t faultRow=UINT32_MAX, faultBit=0, faultPeriod=1, faultCount=0;
    bool faultActive=false;
    uint32_t badBlock=UINT32_MAX, weakPage=UINT32_MAX;
    uint32_t wearLimit=0, cutPercent=0, baseSum=0;
    bool identified=false;
    std::string original, branch;
    bool Identify();
    bool Fork();
    bool RecordChange(uint32_t key, const Byte *p, unsigned n);
    Page cache,staged{};
    std::array<Byte,Save> save;
    uint32_t cached=~0u, pages=0, block=0, chip=0, row=~0u, col=0, map=0, pending=0;
    unsigned saveSize=Save, spiPos=0, stripeAddr=Save;
    uint8_t spiOp=0;
    uint32_t failProgram=0, failErase=0;
    uint64_t programAttempts=0, eraseAttempts=0;
    void TraceFault(const char *operation);
    bool trace=false, window=false, failed=false, selected=false, wel=false, ioError=false;
    struct Retail {
        unsigned slot=0,window=0,address=0,used=0;
        bool enabled=false;
        std::array<Byte,Main> buffer{};
    } retail;
    void SelectRetail();
    bool ReadRetail(unsigned slot,unsigned offset,Byte* dst,unsigned length) const;
    int RetailStart(const Byte*,Byte*,unsigned);
    NCard()=default;
    const Page* Load(uint32_t page);
    bool MountLog(const char* path);
    bool Append(uint32_t key,const Byte* p,unsigned n);
    void Mutation(uint32_t key,const Byte* p,unsigned n);
    void Unhandled(const Byte* cmd, unsigned length, const char* reason);
    void Nand(const Byte* cmd);
    bool MapRead(uint32_t addr,Byte* out,unsigned n);
};
}
