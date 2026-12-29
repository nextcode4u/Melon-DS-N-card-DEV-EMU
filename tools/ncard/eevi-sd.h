// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "FATIO.h"
#include <share.h>
#include <string_view>

namespace eevi {
namespace fs = std::filesystem;
constexpr auto image = "dsi-dumps.img";
constexpr uint64_t capacity = 3ULL << 30;

// FatStorage may reformat when its requested capacity differs from the
// index. Check the new dedicated volume before giving it to the emulator.
static bool ready(const fs::path& path)
{
    const auto index = path.string()+".idx";
    if (!fs::exists(path)) return !fs::exists(index);
    std::string key;
    uint64_t size;
    std::ifstream idx(index);
    if (!(idx >> key >> size) || key!="SIZE" || size!=capacity) return false;
    std::ifstream src(path,std::ios::binary);
    unsigned char sector[512];
    auto word = [&](int i) {
        uint32_t result=0;
        for (int j=3;j>=0;--j) result=(result<<8)|sector[i+j];
        return result;
    };
    auto read = [&](uint64_t lba) {
        src.seekg(lba*512);
        return src.read((char*)sector,512) && sector[510]==0x55 && sector[511]==0xaa;
    };
    if (!read(0)) return false;
    const uint32_t start=word(454), count=word(458);
    return start && count && uint64_t(start)+count<=capacity/512 &&
           read(start) && word(32)==count && sector[11]==0 && sector[12]==2;
}

static bool dumpName(std::string_view name)
{
    for (auto stem : {"nrio_data","nrio_fatimage_dump","nrio-full","udisk-map"}) {
        const size_t n=std::strlen(stem);
        if (name.size()<n || _strnicmp(name.data(),stem,n)) continue;
        auto tail=name.substr(n);
        if (tail.size()==8 && tail[0]=='-' && tail.find_first_not_of("0123456789",1)==4)
            tail.remove_prefix(4);
        return tail.size()==4 && !_stricmp(tail.data(),".bin");
    }
    return false;
}

static bool copyDump(const char* name, uint64_t size, const fs::path& dir)
{
    if (!size || fs::space(dir).available < size) return false;
    const auto dest=dir/name;
    const auto part=dest.string()+".partial";
    FF_FIL file{};
    if (f_open(&file,(std::string("0:/nrioFiles/")+name).c_str(),FA_READ)!=FR_OK) return false;
    HANDLE out=CreateFileA(part.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    bool ok=out!=INVALID_HANDLE_VALUE;
    unsigned char buffer[65536];
    uint64_t remaining=size;
    while (ok && remaining) {
        UINT got=0, want=UINT(std::min<uint64_t>(sizeof buffer,remaining));
        DWORD written=0;
        ok=f_read(&file,buffer,want,&got)==FR_OK && got==want &&
           WriteFile(out,buffer,got,&written,nullptr) && written==got;
        remaining-=want;
    }
    if (f_close(&file)!=FR_OK) ok=false;
    if (out!=INVALID_HANDLE_VALUE) {
        if (!FlushFileBuffers(out)) ok=false;
        if (!CloseHandle(out)) ok=false;
    }
    if (!ok || !MoveFileA(part.c_str(),dest.string().c_str())) return false;
    printf("Exported %s (%llu bytes)\n",dest.string().c_str(),(unsigned long long)size);
    return true;
}

static bool exportImage(const fs::path& path,unsigned& total)
{
    // Read the FAT directly. Never invoke FATStorage::Load on an old image.
    FILE* src=_fsopen(path.string().c_str(),"rb",_SH_DENYWR);
    if (!src) return false;
    melonDS::ff_disk_open([src](BYTE *data,LBA_t sector,UINT count)->UINT {
        if (_fseeki64(src,int64_t(sector)*512,SEEK_SET)) return 0;
        return UINT(std::fread(data,512,count,src));
    },{},0xffffffffu);
    FATFS volume{};
    FF_DIR folder{};
    bool ok=f_mount(&volume,"0:",1)==FR_OK;
    if (ok) {
        auto status=f_opendir(&folder,"0:/nrioFiles");
        ok=status==FR_OK || status==FR_NO_PATH;
        if (status==FR_OK) {
            fs::path dest;
            for (unsigned i=0;ok;++i) {
                FF_FILINFO info{};
                if (i>=65536 || f_readdir(&folder,&info)!=FR_OK) { ok=false; break; }
                if (!info.fname[0]) break;
                if ((info.fattrib&AM_DIR) || !dumpName(info.fname)) continue;
                if (dest.empty()) {
                    for (unsigned j=1; ;++j) {
                        dest=path.parent_path()/(path.stem().string()+"-export-"+std::to_string(j));
                        if (fs::create_directory(dest)) break;
                    }
                }
                ok=copyDump(info.fname,info.fsize,dest);
                if (ok) ++total;
            }
            f_closedir(&folder);
        }
    }
    f_unmount("0:");
    melonDS::ff_disk_close();
    fclose(src);
    return ok;
}

static int exportDumps() try {
    unsigned total=0;
    bool ok=true;
    for (auto file : {image,"dsi-lab.img"}) {
        auto path=fs::path("EeviCart-Lab")/file;
        if (fs::exists(path) && !exportImage(path,total)) {
            fprintf(stderr,"Could not finish %s. Close the emulator and check disk space and image integrity.\n",file);
            ok=false;
        }
    }
    if (!total && ok) puts("No completed dumps found in sd:/nrioFiles.");
    return ok?0:1;
} catch(const fs::filesystem_error& e) {
    fprintf(stderr,"%s\n",e.what());
    return 1;
}
}
