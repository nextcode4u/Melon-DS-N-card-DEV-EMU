// SPDX-License-Identifier: GPL-3.0-or-later
// One worker per mount. WinFsp's single-thread mode serializes FatFs and NRIO.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <algorithm>
#include <atomic>
#include <climits>
#include <thread>
#include <string>
#include <fuse.h>
#include "FATIO.h"

bool mountCart(const char*,uint32_t,const char*,bool&);
void unmountCart();
bool driveHealthy();

namespace {
bool writable;
std::atomic<bool> finished;
std::atomic<unsigned> handles;
std::thread watcher;
decltype(&fsp_fuse_exit) stopFuse;
decltype(&fsp_fuse_get_context) context;

int status(FRESULT fr)
{
    switch (fr) {
    case FR_OK: return 0;
    case FR_NO_FILE: case FR_NO_PATH: return -ENOENT;
    case FR_INVALID_NAME: case FR_INVALID_PARAMETER: return -EINVAL;
    case FR_DENIED: return -EACCES;
    case FR_WRITE_PROTECTED: return -EROFS;
    case FR_EXIST: return -EEXIST;
    case FR_LOCKED: return -EBUSY;
    case FR_NOT_ENOUGH_CORE: return -ENOMEM;
    default: return -EIO;
    }
}

// Keep Windows volume maintenance files out of the cartridge's root.
bool allowed(const char *path)
{
    if (!writable || !path || path[0]!='/' || !path[1] || strchr(path,':')) return false;
    for (auto name:{"/System Volume Information","/$RECYCLE.BIN","/RECYCLER"}) {
        auto len=strlen(name);
        if (!_strnicmp(path,name,len) && (!path[len] || path[len]=='/')) return false;
    }
    return true;
}

void describe(const FF_FILINFO &info,struct fuse_stat *s)
{
    *s={};
    bool dir=info.fattrib & AM_DIR;
    s->st_mode=(dir ? 0040555 : 0100444) | (writable && !(info.fattrib&AM_RDO) ? 0222 : 0);
    s->st_nlink=dir ? 2 : 1;
    s->st_size=dir ? 0 : info.fsize;
    s->st_blocks=(s->st_size+511)/512;
    s->st_blksize=512;
    std::tm t{};
    t.tm_year=80+(info.fdate>>9);
    t.tm_mon=((info.fdate>>5)&15)-1;
    t.tm_mday=info.fdate&31;
    t.tm_hour=info.ftime>>11;
    t.tm_min=(info.ftime>>5)&63;
    t.tm_sec=(info.ftime&31)*2;
    t.tm_isdst=-1;
    s->st_atim.tv_sec=s->st_ctim.tv_sec=s->st_mtim.tv_sec=info.fdate ? std::mktime(&t) : 315532800;
}

// Keep one sequential writer across Windows requests. Closing on every
// 64 KiB request would rewrite the directory and both FAT copies repeatedly.
// A second writer, a metadata mutation, FlushFileBuffers or close drains it.
FF_FIL stream{};
std::string active;
bool fault=false;
int drain()
{
    if (!active.empty()) {
        if (f_close(&stream)!=FR_OK) fault=true;
        active.clear();
    }
    return fault ? -EIO : 0;
}

int attributes(const char *path,struct fuse_stat *s)
{
    FF_FILINFO info{};
    if (!strcmp(path,"/")) info.fattrib=AM_DIR;
    else if (auto err=status(f_stat(path,&info))) return err;
    if (path==active) info.fsize=f_size(&stream);
    describe(info,s);
    return 0;
}

int list(const char *path,void *buf,fuse_fill_dir_t fill,fuse_off_t,struct fuse_file_info*)
{
    if (drain()) return -EIO;
    FF_DIR dir{};
    int err=status(f_opendir(&dir,path));
    if (err) return err;
    FF_FILINFO entry;
    while (!(err=status(f_readdir(&dir,&entry))) && entry.fname[0]) {
        struct fuse_stat st;
        describe(entry,&st);
        if (fill(buf,entry.fname,&st,0)) break;
    }
    f_closedir(&dir);
    return err;
}

int space(const char*,struct fuse_statvfs *s)
{
    FATFS *fs;
    DWORD free;
    if (int err=status(f_getfree("0:",&free,&fs))) return err;
    *s={};
    s->f_bsize=s->f_frsize=512;
    s->f_blocks=uint64_t(fs->n_fatent-2)*fs->csize;
    s->f_bavail=s->f_bfree=uint64_t(free)*fs->csize;
    s->f_namemax=255;
    return 0;
}

// FatFs may publish FAT sectors before close. Record the first allocation
// and checkpoint long copies so a lost reader leaves a reachable prefix.
// This cannot make updates to the FAT and directory atomic.
int writeData(FF_FIL *f,const void *src,UINT n,UINT *actual)
{
    constexpr FSIZE_t interval=8u*1024*1024;
    const auto before=f_size(f);
    if (int err=status(f_write(f,src,n,actual))) return err;
    const auto after=f_size(f);
    if ((!before && after) || before/interval!=after/interval) {
        if (f_sync(f)!=FR_OK) {
            fault=true;
            return -EIO;
        }
    }
    return 0;
}

// FatFs has no sparse files. Never expose bytes left in previously freed clusters.
int position(FF_FIL *f,FSIZE_t off)
{
    if (off<=f_size(f)) return status(f_lseek(f,off));
    if (int err=status(f_lseek(f,f_size(f)))) return err;
    static const char zeros[65536]={};
    while (f_tell(f)<off) {
        UINT n=std::min<FSIZE_t>(sizeof zeros,off-f_tell(f)),wrote=0;
        if (int err=writeData(f,zeros,n,&wrote)) return err;
        if (wrote!=n) return -ENOSPC;
    }
    return 0;
}

int transfer(const char *path,char *dst,const char *src,size_t n,fuse_off_t off)
{
    if (!dst && !allowed(path)) return -EACCES;
    if (off<0 || off>UINT32_MAX || n>INT_MAX || n>UINT32_MAX-uint64_t(off)) return -EFBIG;
    if (fault) return -EIO;
    if (dst || path!=active) {
        if (drain()) return -EIO;
        if (int err=status(f_open(&stream,path,dst ? FA_READ : FA_WRITE))) return err;
        active=path;
    }
    UINT actual=0;
    int err=0;
    if (dst && off>=f_size(&stream)) actual=0;
    else if (!(err=position(&stream,off))) {
        if (dst) err=status(f_read(&stream,dst,n,&actual));
        else if (src) {
            err=writeData(&stream,src,n,&actual);
            if (!err && actual<n) err=-ENOSPC;
        } else err=status(f_truncate(&stream));
    }
    if (err==-EIO) fault=true;
    if ((err || !src) && drain()) return -EIO;
    return err ? err : int(actual);
}

int createFile(const char *path,fuse_mode_t,struct fuse_file_info*)
{
    if (!allowed(path)) return -EACCES;
    if (drain()) return -EIO;
    FF_FIL f{};
    if (int err=status(f_open(&f,path,FA_WRITE|FA_CREATE_NEW))) return err;
    if (int err=status(f_close(&f))) return err;
    ++handles;
    return 0;
}

int setTimes(const char *path,const struct fuse_timespec tv[2])
{
    if (!allowed(path)) return -EACCES;
    if (drain()) return -EIO;
    time_t value=tv ? tv[1].tv_sec : std::time(nullptr);
    std::tm t{};
    if (localtime_s(&t,&value) || t.tm_year<80 || t.tm_year>207) return -EINVAL;
    FF_FILINFO info{};
    info.fdate=((t.tm_year-80)<<9)|((t.tm_mon+1)<<5)|t.tm_mday;
    info.ftime=(t.tm_hour<<11)|(t.tm_min<<5)|(t.tm_sec/2);
    return status(f_utime(path,&info));
}

void *init(struct fuse_conn_info *conn)
{
    conn->want |= FSP_FUSE_CAP_READDIR_PLUS | FSP_FUSE_CAP_CASE_INSENSITIVE;
    if (!writable) conn->want |= FSP_FUSE_CAP_READ_ONLY;
    auto instance=context(fsp_fuse_env())->fuse;
    watcher=std::thread([instance]{
        HANDLE input=GetStdHandle(STD_INPUT_HANDLE);
        while (!finished) {
            Sleep(150);
            DWORD n=0;
            bool disconnected=!driveHealthy() || !PeekNamedPipe(input,nullptr,0,nullptr,&n,nullptr);
            if (!disconnected && !n) continue;
            if (!disconnected) {
                char cmd;
                ReadFile(input,&cmd,1,&n,nullptr);
                if (handles) {
                    std::fprintf(stderr,"Close open files before ejecting.\n");
                    continue;
                }
            }
            if (!finished) stopFuse(fsp_fuse_env(),instance);
            return;
        }
    });
    return nullptr;
}

struct fuse_operations operations()
{
    struct fuse_operations ops{};
    ops.init=init;
    ops.destroy=[](void*) {finished=true; if (watcher.joinable()) watcher.join();};
    ops.getattr=attributes;
    ops.readdir=list;
    ops.statfs=space;
    ops.open=[](const char*,struct fuse_file_info*){++handles;return 0;};
    ops.release=[](const char*,struct fuse_file_info*){int err=drain(); --handles;return err;};
    ops.read=[](const char *p,char *b,size_t n,fuse_off_t off,struct fuse_file_info*){
        return transfer(p,b,nullptr,n,off);
    };
    if (writable) {
        ops.create=createFile;
        ops.mkdir=[](const char *p,fuse_mode_t){if (drain()) return -EIO; return allowed(p)?status(f_mkdir(p)):-EACCES;};
        ops.rmdir=ops.unlink=[](const char *p){if (drain()) return -EIO; return allowed(p)?status(f_unlink(p)):-EACCES;};
        ops.rename=[](const char *a,const char *b){
            if (drain()) return -EIO;
            return allowed(a)&&allowed(b)?status(f_rename(a,b)):-EACCES;
        };
        ops.write=[](const char *p,const char *b,size_t n,fuse_off_t off,struct fuse_file_info*){
            return transfer(p,nullptr,b,n,off);
        };
        ops.truncate=[](const char *p,fuse_off_t off){return transfer(p,nullptr,nullptr,0,off);};
        ops.utimens=setTimes;
        ops.flush=[](const char*,struct fuse_file_info*){return drain();};
        ops.fsync=[](const char*,int,struct fuse_file_info*){return drain();};
    }
    return ops;
}
}

int runDrive(int argc,char **argv)
{
    // drive LETTER ro|rw virtual ID JOURNAL  or  drive LETTER ro|rw reader PORT
    if (argc<5 || strlen(argv[1])!=1 || argv[1][0]<'D' || argv[1][0]>'Z') return 2;
    const char letter=argv[1][0];
    DWORD used=GetLogicalDrives();
    if (!used || (used & (1u<<(letter-'A')))) {
        std::fprintf(stderr,"Drive letter unavailable. Choose another letter.\n");
        return 2;
    }
    writable=!strcmp(argv[2],"rw");
    if (!writable && strcmp(argv[2],"ro")) return 2;
    bool reader=!strcmp(argv[3],"reader");
    if (reader ? argc!=5 : (strcmp(argv[3],"virtual") || argc!=6)) return 2;
    if (reader && writable) {
#ifndef NCARD_EEVI_SERVICE
        return 2;
#else
        auto consent=std::getenv("MELONDS_LAB_DRIVE_WRITE");
        if (!consent || strcmp(consent,argv[4])) return 2;
#endif
    }
    wchar_t pf[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr,CSIDL_PROGRAM_FILESX86,nullptr,0,pf))) return 2;
    auto dll=std::wstring(pf)+L"\\WinFsp\\bin\\winfsp-x64.dll";
    auto module=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) {
        std::fprintf(stderr,"Install WinFsp 2.1 for Windows x64 to use Explorer drives.\n");
        return 2;
    }
    const auto mainFn=reinterpret_cast<decltype(&fsp_fuse_main_real)>(GetProcAddress(module,"fsp_fuse_main_real"));
    stopFuse=reinterpret_cast<decltype(stopFuse)>(GetProcAddress(module,"fsp_fuse_exit"));
    context=reinterpret_cast<decltype(context)>(GetProcAddress(module,"fsp_fuse_get_context"));
    if (!mainFn || !stopFuse || !context) {
        std::fprintf(stderr,"The WinFsp FUSE interface is unavailable. Check your WinFsp installation.\n");
        return 2;
    }
    auto source=reader ? std::string("eevicart:")+argv[4] : "nand.bin";
    std::fprintf(stderr,"Reading cartridge and FAT...\n");
    bool requestedWrite=writable;
    if (!mountCart(source.c_str(),reader?0:strtoul(argv[4],nullptr,0),reader?nullptr:argv[5],writable))
        return requestedWrite && !writable ? 44 : 1;
    char program[]="melonDS", single[]="-s", fg[]="-f", options[]="-ovolname=NCard,uid=-1,gid=-1,FileInfoTimeout=0", drive[]={letter,':',0};
    char *args[]={program,single,fg,options,drive,nullptr};
    auto ops=operations();
    int ret=mainFn(fsp_fuse_env(),5,args,&ops,sizeof ops,nullptr);
    finished=true;
    if (watcher.joinable()) watcher.join();
    if (drain() || !driveHealthy()) {
        std::fprintf(stderr,"Drive I/O failed. Verify the cartridge in nrioTool before further writes.\n");
        ret=1;
    }
    unmountCart();
    return ret;
}
