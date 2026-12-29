// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone Windows DS test window. Optional read-only EeviCart source.
#include "NDS.h"
#include "DSi.h"
#include "Args.h"
#include "FreeBIOS.h"
#include "NCard.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fstream>
#include <thread>
#include <mutex>
#include <chrono>
#include <cstdio>
#include <cstdarg>
#include <filesystem>
#include <atomic>
#include <vector>
#include "eevi-sd.h"
#ifdef NCARD_EEVI_SERVICE
#include "eevi-battery.h"
#endif

static std::atomic<bool> running{true};
namespace melonDS::Platform
{
void SignalStop(StopReason, void *) { running = false; }
void Log(LogLevel l, const char *fmt, ...)
{
    if (l < Warn)
        return;
    va_list a;
    va_start(a, fmt);
    vfprintf(stderr, fmt, a);
    va_end(a);
}
struct Thread
{
    std::thread t;
};
Thread *Thread_Create(std::function<void()> f) { return new Thread{std::thread(f)}; }
void Thread_Wait(Thread *t)
{
    if (t->t.joinable())
        t->t.join();
}
void Thread_Free(Thread *t)
{
    Thread_Wait(t);
    delete t;
}
struct Mutex
{
    std::mutex m;
};
Mutex *Mutex_Create() { return new Mutex; }
void Mutex_Free(Mutex *m) { delete m; }
void Mutex_Lock(Mutex *m) { m->m.lock(); }
void Mutex_Unlock(Mutex *m) { m->m.unlock(); }
bool Mutex_TryLock(Mutex *m) { return m->m.try_lock(); }
struct Semaphore
{
    HANDLE s;
};
Semaphore *Semaphore_Create() { return new Semaphore{CreateSemaphoreA(nullptr, 0, LONG_MAX, nullptr)}; }
void Semaphore_Free(Semaphore *s)
{
    CloseHandle(s->s);
    delete s;
}
void Semaphore_Wait(Semaphore *s) { WaitForSingleObject(s->s, INFINITE); }
bool Semaphore_TryWait(Semaphore *s, int ms) { return WaitForSingleObject(s->s, ms) == WAIT_OBJECT_0; }
void Semaphore_Reset(Semaphore *s)
{
    while (Semaphore_TryWait(s, 0))
    {
    }
}
void Semaphore_Post(Semaphore *s, int n) { ReleaseSemaphore(s->s, n, nullptr); }
void Sleep(u64 u) { std::this_thread::sleep_for(std::chrono::microseconds(u)); }
u64 GetUSCount()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
u64 GetMSCount() { return GetUSCount() / 1000; }
// Only the private virtual SD and its FATStorage index are accessible.
static std::string sdImage;
struct FileHandle { FILE* fp; };
static bool allowed(const std::string& p) {
    return !sdImage.empty() && (p == sdImage || p == sdImage + ".idx");
}
std::string GetLocalFilePath(const std::string& name) { return allowed(name) ? name : ""; }
FileHandle* OpenFile(const std::string& path, FileMode mode) {
    if (!allowed(path)) return nullptr;
    const bool writing = mode & FileMode::Write;
    const bool keep = mode & FileMode::Preserve;
    const bool create = !(mode & FileMode::NoCreate);
    FILE* fp = std::fopen(path.c_str(), !writing ? "rb" : keep ? "r+b" : "w+b");
    if (!fp && writing && keep && create && errno==ENOENT)
        fp = std::fopen(path.c_str(), "w+b");
    return fp ? new FileHandle{fp} : nullptr;
}
FileHandle* OpenLocalFile(const std::string& path, FileMode mode) { return OpenFile(path,mode); }
bool FileExists(const std::string& name) { return allowed(name) && std::filesystem::is_regular_file(name); }
bool LocalFileExists(const std::string& name) { return FileExists(name); }
bool CheckFileWritable(const std::string& name) { return allowed(name); }
bool CheckLocalFileWritable(const std::string& name) { return allowed(name); }
bool CloseFile(FileHandle* f) { bool ok=std::fclose(f->fp)==0; delete f; return ok; }
bool IsEndOfFile(FileHandle* f) { return std::feof(f->fp)!=0; }
bool FileReadLine(char* s,int n,FileHandle* f) { return std::fgets(s,n,f->fp)!=nullptr; }
u64 FilePosition(FileHandle* f) { return _ftelli64(f->fp); }
bool FileSeek(FileHandle* f,s64 pos,FileSeekOrigin origin) {
    return !_fseeki64(f->fp,pos,origin==FileSeekOrigin::Start ? SEEK_SET :
                       origin==FileSeekOrigin::Current ? SEEK_CUR : SEEK_END);
}
void FileRewind(FileHandle* f) { std::rewind(f->fp); }
u64 FileRead(void* data,u64 size,u64 n,FileHandle* f) { return std::fread(data,size,n,f->fp); }
bool FileFlush(FileHandle* f) { return !std::fflush(f->fp); }
u64 FileWrite(const void* data,u64 size,u64 n,FileHandle* f) { return std::fwrite(data,size,n,f->fp); }
u64 FileWriteFormatted(FileHandle* f,const char* fmt,...) {
    va_list ap; va_start(ap,fmt); int count=std::vfprintf(f->fp,fmt,ap); va_end(ap);
    return count<0 ? 0 : count;
}
u64 FileLength(FileHandle* f) {
    auto original=FilePosition(f);
    if(!FileSeek(f,0,FileSeekOrigin::End))return 0;
    auto length=FilePosition(f);
    FileSeek(f,original,FileSeekOrigin::Start);
    return length;
}
void WriteNDSSave(const u8 *savedata, u32 savelen, u32 writeoffset, u32 writelen, void *userdata) {}
void WriteGBASave(const u8 *savedata, u32 savelen, u32 writeoffset, u32 writelen, void *userdata) {}
void WriteFirmware(const Firmware &firmware, u32 writeoffset, u32 writelen, void *userdata) {}
void WriteDateTime(int year, int month, int day, int hour, int minute, int second, void *userdata) {}
void MP_Begin(void *userdata) {}
void MP_End(void *userdata) {}
int MP_SendPacket(u8 *data, int len, u64 timestamp, void *userdata) { return {}; }
int MP_RecvPacket(u8 *data, u64 *timestamp, void *userdata) { return {}; }
int MP_SendCmd(u8 *data, int len, u64 timestamp, void *userdata) { return {}; }
int MP_SendReply(u8 *data, int len, u64 timestamp, u16 aid, void *userdata) { return {}; }
int MP_SendAck(u8 *data, int len, u64 timestamp, void *userdata) { return {}; }
int MP_RecvHostPacket(u8 *data, u64 *timestamp, void *userdata) { return {}; }
u16 MP_RecvReplies(u8 *data, u64 timestamp, u16 aidmask, void *userdata) { return {}; }
int Net_SendPacket(u8 *data, int len, void *userdata) { return {}; }
int Net_RecvPacket(u8 *data, void *userdata) { return {}; }
void Camera_Start(int num, void *userdata) {}
void Camera_Stop(int num, void *userdata) {}
void Camera_CaptureFrame(int num, u32 *frame, int width, int height, bool yuv, void *userdata) {}
void Mic_Start(void *userdata) {}
void Mic_Stop(void *userdata) {}
int Mic_ReadInput(s16 *data, int maxlength, void *userdata) { return {}; }
AACDecoder *AAC_Init() { return {}; }
void AAC_DeInit(AACDecoder *dec) {}
bool AAC_Configure(AACDecoder *dec, int frequency, int channels) { return {}; }
bool AAC_DecodeFrame(AACDecoder *dec, const void *input, int inputlen, void *output, int outputlen)
{
    return {};
}
bool Addon_KeyDown(KeyType type, void *userdata) { return {}; }
void Addon_RumbleStart(u32 len, void *userdata) {}
void Addon_RumbleStop(void *userdata) {}
float Addon_MotionQuery(MotionQueryType type, void *userdata) { return {}; }
DynamicLibrary *DynamicLibrary_Load(const char *lib) { return {}; }
void DynamicLibrary_Unload(DynamicLibrary *lib) {}
void *DynamicLibrary_LoadFunction(DynamicLibrary *lib, const char *name) { return {}; }
} // namespace melonDS::Platform
static bool physicalSession=false;
static LRESULT CALLBACK windowProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_CLOSE)
    {
        if (physicalSession && MessageBoxA(h,
            "Close only when nrioTool is idle. Interrupting a write can damage the cartridge. Close now?",
            "Physical DS-Linker session",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES) return 0;
        running = false;
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
int main(int argc, char **argv)
{
    if (argc==2 && !std::strcmp(argv[1],"--export-dumps")) return eevi::exportDumps();
#ifdef NCARD_EEVI_SERVICE
    if ((argc==3 || argc==4) && !std::strcmp(argv[1],"--battery"))
        return melonDS::NDSCart::EeviBattery::run(argv[2],argc==4?argv[3]:nullptr);
#endif
    if (argc < 3 || argc > 4)
    {
        puts("Usage: NCard.exe IMAGE_DIRECTORY|eevicart:COM5 LAUNCHER [frames]");
        return 2;
    }
    namespace fs = std::filesystem;
    const std::string source=argv[1];
#ifdef NCARD_EEVI_SERVICE
    const bool physical=source.rfind("eeviwrite:",0)==0;
    const bool snapshot=source.rfind("eevisave:",0)==0;
    if (physical && (argc!=3 || std::strcmp(argv[2],"nrioTool.nds"))) {
        puts("Physical mode requires eeviwrite:COMx nrioTool.nds");
        return 2;
    }
#else
    constexpr bool physical=false, snapshot=false;
    if (source.rfind("eeviwrite:",0)==0 || source.rfind("eevisave:",0)==0) return 2;
#endif
    // Scripted lab input must never confirm a real write.
    if (physical) _putenv_s("MELONDS_NCARD_KEYS","");
    physicalSession=physical;
    const bool live = physical || snapshot || source.rfind("eevicart:",0)==0;
    fs::path dir = live ? "EeviCart-Lab" : argv[1];
    if (live)
    {
        std::error_code error;
        fs::create_directories(dir,error);
        if (error) return 2;
        for (auto key : {"MELONDS_NCARD_USB","MELONDS_NCARD_USB_TEST","MELONDS_NCARD_BOOT",
                         "MELONDS_NCARD_FORK","MELONDS_NCARD_STATE","MELONDS_NCARD_ID"})
            _putenv_s(key,"");
        _putenv_s("MELONDS_NCARD",argv[1]);
        _putenv_s("MELONDS_NCARD_DSI","1");
        _putenv_s("MELONDS_NCARD_LAB_SD","1");
        if (physical) puts("PHYSICAL WRITES ON. NAND and SRAM changes persist. Keep the reader connected.");
        else if (snapshot) puts("Read-only cartridge. SRAM snapshot. Guest changes disappear on exit.");
        else puts("EeviCart read-only. Virtual NAND changes and simulated SRAM disappear on exit.");
    }
    std::string id;
    if (!live) std::ifstream(dir / "id.txt") >> id;
    if (!live) _putenv_s("MELONDS_NCARD", (dir / "nand.bin").string().c_str());
    auto overlay = dir / "changes.ncs";
    const char* branch = std::getenv("MELONDS_NCARD_FORK");
    if (branch && *branch)
    {
        if (std::strspn(branch,"0123456789") != std::strlen(branch)) return 2;
        overlay += std::string(".fork-") + branch;
        if (!fs::is_regular_file(overlay)) return 2;
    }
    const char* test = std::getenv("MELONDS_NCARD_USB_TEST");
    const char* board = std::getenv("MELONDS_NCARD_USB");
    bool simulated = board && (!std::strcmp(board,"d12") || !std::strcmp(board,"d14"))
                      && test && std::strcmp(test,"1")==0;
    if (!live) _putenv_s("MELONDS_NCARD_STATE", simulated ? "" : overlay.string().c_str());
    if (!live) _putenv_s("MELONDS_NCARD_ID", id.c_str());
    std::vector<unsigned char> rom;
    if (std::string(argv[2]) == "@installed")
    {
        if (live || simulated) return 2; // no firmware in the volatile base
        auto dev = melonDS::NDSCart::NCard::FromEnv();
        if (!dev)
            return 4;
        // Synthetic uDisk secondary table. Read the installed DS payload
        // over Slot-1 before giving it to melonDS direct boot.
        unsigned char footer[8], scratch[512]{};
        if (!dev->Read(0x5fff8, footer, 8) || memcmp(footer, "\x03\0\0\0gao", 8))
        {
            puts("No complete secondary map");
            return 5;
        }
        for (unsigned char op : {7, 8, 9})
        {
            unsigned char cmd[8] = {0xc1, op, (unsigned char)(op == 8 ? 4 : 0)};
            dev->Start(cmd, scratch, 4);
        }
        unsigned size = 512;
        for (unsigned off = 0; off < size; off += 512)
        {
            unsigned char c[8] = {0xb7, 0, (unsigned char)(off >> 16), (unsigned char)(off >> 8), 0};
            if (dev->Start(c, scratch, 512) != 0 || dev->Unknown)
                return 5;
            if (off == 0)
            {
                memcpy(&size, scratch + 0x80, 4);
                if (size < 512 || size > 6 * 131072)
                    return 5;
                rom.resize(size);
            }
            memcpy(rom.data() + off, scratch, std::min(512u, size - off));
        }
    }
    else
    {
        std::ifstream app(argv[2], std::ios::binary | std::ios::ate);
        if ((!live && id.empty()) || !app || app.tellg() < 512 || app.tellg() > 0x2000000)
        {
            puts("Invalid image directory or launcher");
            return 2;
        }
        rom.resize(app.tellg());
        app.seekg(0);
        if (!app.read((char *)rom.data(), rom.size()))
            return 2;
    }
    const char* mode = std::getenv("MELONDS_NCARD_DSI");
    const bool twl=mode && std::strcmp(mode,"1")==0;
    std::unique_ptr<melonDS::NDS> nds;
    if(twl) {
        if(!((rom[0x12]&2)) || simulated) {
            std::fprintf(stderr,"Choose a DSi-capable launcher for native DSi mode.\n");
            return 2;
        }
        melonDS::DSiArgs args;
        args.Firmware=melonDS::Firmware(1);
        args.ARM9iBIOS=std::make_unique<melonDS::DSiBIOSImage>(melonDS::FreeBIOSGetTwlArm9());
        args.ARM7iBIOS=std::make_unique<melonDS::DSiBIOSImage>(melonDS::FreeBIOSGetTwlArm7());
        auto sdPath=dir/(live ? eevi::image : "dsi-lab.img");
        if (live && !eevi::ready(sdPath)) {
            puts("Unexpected dump SD or index. Keep both files together. Move them aside to start a new SD.");
            return 10;
        }
        if (live) puts("3 GiB virtual SD. After closing, run Export-Dumps.cmd to copy completed NAND dumps to Windows.");
        melonDS::Platform::sdImage=sdPath.string();
        args.DSiSDCard.emplace(melonDS::Platform::sdImage,live ? eevi::capacity : 256ULL<<20,false);
        // Direct boot alone leaves NitroFS unavailable to nrioTool.
        // Keep its virtual SD copy in sync before handing the card to the guest.
        if (live && !_stricmp(fs::path(argv[2]).filename().string().c_str(),"nrioTool.nds")) {
            constexpr auto name="nrioTool.nds";
            auto& sd=*args.DSiSDCard;
            std::vector<unsigned char> back(rom.size()+1);
            auto matches=[&]() {
                return sd.ReadFile(name,0,back.size(),back.data())==rom.size() &&
                    !std::memcmp(rom.data(),back.data(),rom.size());
            };
            if (!matches() && (!sd.InjectFile(name,rom.data(),rom.size()) || !matches())) {
                puts("Could not verify nrioTool.nds on virtual SD. Check available space.");
                return 11;
            }
        }
        nds=std::make_unique<melonDS::DSi>(std::move(args));
    } else nds=std::make_unique<melonDS::NDS>();
    auto cart = melonDS::NDSCart::ParseROM(rom.data(), rom.size());
    if (!cart)
        return 3;
    nds->SetNDSCart(std::move(cart));
    nds->Reset();
    nds->SetupDirectBoot("launcher.nds");
    if (!nds->NDSCartSlot.HasNCard())
        return 4;
    nds->Start();
    // A bounded reader smoke run uses no host input or window.
    if (live && argc == 4)
    {
        const unsigned frames = std::stoul(argv[3]);
        for (unsigned i=0; i<frames; ++i)
        {
            nds->RunFrame();
            if (nds->NDSCartSlot.NCardReaderFailed()) return 9;
        }
        return 0;
    }
    WNDCLASSA wc{};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = "NCard";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassA(&wc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rect{0, 0, 512, 768};
    AdjustWindowRect(&rect, style, false);
    HWND h = CreateWindowA("NCard", physical ? "EeviCart | PHYSICAL WRITES ON | NAND + SRAM" :
                           snapshot ? "EeviCart | Read only | SRAM snapshot" : live ? "EeviCart | Read-only cart | Simulated SRAM" : twl ? "melonDS | N-Card lab | DSi" : "melonDS | N-Card lab", style | WS_VISIBLE, CW_USEDEFAULT,
                           CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top, nullptr,
                           nullptr, wc.hInstance, nullptr);
    if (!h)
        return 5;
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), 256, -192, 1, 32, BI_RGB};
    auto down = [&](int k) { return GetForegroundWindow() == h && (GetAsyncKeyState(k) & 0x8000); };
    int keys[] = {'A', 'B', 'S', 'T', VK_RIGHT, VK_LEFT, VK_UP, VK_DOWN, 'R', 'L', 'X', 'Y'};
    std::unique_ptr<melonDS::Savestate> checkpoint;
    bool wasSave = false, wasRestore = false;
    unsigned limit = argc == 4 ? std::stoul(argv[3]) : 0;
    for (unsigned i = 0; running && (!limit || i < limit); ++i)
    {
        auto start = std::chrono::steady_clock::now();
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        const bool saveKey = down(VK_F5), loadKey = down(VK_F8);
        if (!live && twl && (saveKey || loadKey)) SetWindowTextA(h,"N-Card lab | DSi checkpoints disabled (external SD)");
        if (!twl && saveKey && !wasSave && !loadKey)
        {
            auto slot = std::make_unique<melonDS::Savestate>();
            if (nds->DoSavestate(slot.get()) && !slot->Error)
            {
                checkpoint = std::move(slot);
                SetWindowTextA(h, "N-Card lab | Checkpoint saved (F8 to load)");
            }
            else SetWindowTextA(h, "N-Card lab | Checkpoint failed");
        }
        if (!twl && loadKey && !wasRestore && !saveKey && checkpoint)
        {
            melonDS::Savestate restore(checkpoint->Buffer(), checkpoint->Length(), false);
            if (!nds->DoSavestate(&restore) || restore.Error)
            {
                std::fprintf(stderr, "Checkpoint load failed. Stopping session.\n");
                return 7;
            }
            SetWindowTextA(h, "N-Card lab | Restored to a new overlay (see console)");
        }
        wasSave = saveKey;
        wasRestore = loadKey;
        unsigned mask = 0xfff;
        for (int j = 0; j < 12; j++)
            if (down(keys[j]))
                mask ^= 1u << j;
        nds->SetKeyMask(mask);
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(h, &pt);
        if (down(VK_LBUTTON) && pt.x >= 0 && pt.x < 512 && pt.y >= 384 && pt.y < 768)
            nds->TouchScreen(pt.x / 2, pt.y / 2 - 192);
        else
            nds->ReleaseScreen();
        nds->RunFrame();
        if (nds->NDSCartSlot.NCardReaderFailed()) return 9;
        if (simulated && i >= 600) break;
        void* frames[2]{};
        if (!nds->GPU.GetFramebuffers(&frames[0], &frames[1])) continue;
        HDC dc = GetDC(h);
        for (int screen = 0; screen < 2; screen++)
        {
            auto pixels = frames[screen];
            StretchDIBits(dc, 0, screen * 384, 512, 384, 0, 0, 256, 192, pixels, &bi, DIB_RGB_COLORS,
                          SRCCOPY);
        }
        ReleaseDC(h, dc);
        if (!limit)
            std::this_thread::sleep_until(start + std::chrono::microseconds(16715));
    }
    DestroyWindow(h);
    if (simulated)
        return nds->GBACartSlot.WriterPassed() ? 0 : 8;
    return limit && !running ? 6 : 0;
}
