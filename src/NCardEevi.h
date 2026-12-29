// SPDX-License-Identifier: GPL-3.0-or-later
// EeviCart USB CDC transport. Normal builds support only fixed read sequences.
// https://github.com/Eevitronics/eevicart-serial-api/blob/main/PROTOCOL.md
#pragma once
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>
#ifdef NCARD_EEVI_SERVICE
#include <filesystem>
#include <set>
#include <memory>
#include <algorithm>
#include <string>
#ifdef _WIN32
#include <io.h>
#endif
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace melonDS::NDSCart {
class EeviReader {
    friend struct EeviMapCheck;
#ifdef NCARD_EEVI_SCRATCH
    friend class EeviScratch;
#endif
    using U8=uint8_t;
    using Clock=std::chrono::steady_clock;
    using Cmd=std::array<U8,8>;
    // One outstanding request. 0.7.0 returns a device-side counter on
    // bus replies, so validate those by opcode, length and CRC.
    static constexpr U8 seq=0;
    bool failed=false, attached=false;
    uint32_t setup=0;
#ifdef NCARD_EEVI_SERVICE
    bool serviceBoard=false;
    friend struct EeviBattery;
#endif
#ifdef _WIN32
    HANDLE fd=INVALID_HANDLE_VALUE;
#else
    int fd=-1;
#endif
    bool fail(const char *msg) {
        if (!failed) std::fprintf(stderr,"EeviCart: %s\n",msg);
        failed=true;
        return false;
    }
    static uint32_t word(const U8 *b) {
        return b[0]|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);
    }
    static void put(U8 *b,uint32_t x) {
        for (int i=0;i<4;i++) b[i]=U8(x>>(8*i));
    }
    static uint32_t crc(const U8 *p,size_t n) {
        uint32_t c=~0u;
        while(n--) {
            c^=*p++;
            for (int i=0;i<8;i++) c=(c>>1)^((c&1)?0xedb88320:0);
        }
        return ~c;
    }
    bool transfer(U8 *p,unsigned n,bool sending,Clock::time_point deadline) {
        while (n) {
            if (Clock::now()>=deadline) return fail("Serial timeout. Reconnect the reader.");
#ifdef _WIN32
            DWORD done=0;
            if (!(sending ? WriteFile(fd,p,n,&done,nullptr) : ReadFile(fd,p,n,&done,nullptr)))
                return fail("USB serial transfer failed.");
#else
            pollfd event{fd,short(sending?POLLOUT:POLLIN),0};
            int rc=poll(&event,1,100);
            if (!rc) continue;
            if (rc<0 || (event.revents&(POLLERR|POLLHUP|POLLNVAL))) return fail("Serial port disconnected.");
            ssize_t done=sending?write(fd,p,n):read(fd,p,n);
            if (done<=0) return fail("USB serial transfer failed.");
#endif
            n-=done; p+=done;
        }
        return true;
    }
    bool request(U8 op,const U8 *src,unsigned n,U8 *out,unsigned want) {
#if defined(NCARD_EEVI_SCRATCH) || defined(NCARD_EEVI_SERVICE)
        constexpr unsigned maxPayload=527;
#ifdef NCARD_EEVI_SERVICE
        if (op==0x31 || op==0x41) {
            if (failed || !src || (op==0x31 ? n!=10 || want!=word(src+4) || want>8192 :
                !writable || n!=139 || word(src+4)!=128 || src[8]!=3 || src[9]!=128 || src[10]!=0)) return false;
        } else
#endif
        if (op==0x15) {
            if (failed || n!=maxPayload || !src || src[0]!=0xd3 || word(src+8)!=512) return false;
        } else
#else
        constexpr unsigned maxPayload=15;
#endif
        if (failed || n>15 || (op!=0 && op!=9 && op!=0x10)) return false;
        U8 tx[11+maxPayload]={0xaa,op,seq};
        put(tx+3,n);
        if (n) std::memcpy(tx+7,src,n);
        put(tx+7+n,crc(tx+1,6+n));
        auto deadline=Clock::now()+std::chrono::seconds(3);
        if (!transfer(tx,11+n,true,deadline)) return false;
        for (;;) {
            U8 lead;
            do { if (!transfer(&lead,1,false,deadline)) return false; } while (lead!=0xaa);
            U8 header[6];
            if (!transfer(header,6,false,deadline)) return false;
            unsigned size=word(header+2);
            if (size>8192) return fail("Oversized packet.");
            packet.resize(10+size);
            std::memcpy(packet.data(),header,6);
            if (!transfer(packet.data()+6,size+4,false,deadline)) return false;
            U8 *body=packet.data()+6;
            uint32_t sum=word(body+size);
            if (sum!=crc(packet.data(),6+size)) {
                U8 legacy[]={header[0],header[1],1,0,body[0]};
                if (!(header[0]&128) || size!=1 || sum!=crc(legacy,5)) return fail("Bad USB packet CRC.");
            }
            if (header[0]==0x61 && size==1) continue;
            if (header[0]==0x60 && size==1) {
                if (attached) return fail("Cartridge changed. Close this session.");
                continue;
            }
            if (header[0]==(op|128) && size==1) {
                std::fprintf(stderr,"EeviCart: request %02X refused (%02X)\n",op,body[0]);
                return fail(body[0]==16?"No cartridge.":"Reader rejected command.");
            }
            if (header[0]!=op || (op!=0x10 && header[1]!=seq) || size!=want)
                { std::fprintf(stderr,"EeviCart: wanted %02X seq %u len %u, received %02X seq %u len %u\n",op,seq,want,header[0],header[1],size); return fail("Unexpected USB reply."); }
            if (size) std::memcpy(out,body,size);
            return true;
        }
    }
    std::vector<U8> packet;
    bool bus(Cmd command,U8 *out,unsigned count=4,unsigned delay=0,bool chunks=false) {
        U8 b[15]={};
        std::memcpy(b,command.data(),8);
        put(b+8,count|(delay<<16));
        b[12]=1;b[13]=4;b[14]=chunks;
        return request(0x10,b,sizeof b,out,count);
    }
#if defined(NCARD_EEVI_SCRATCH) || defined(NCARD_EEVI_SERVICE)
    using Page=std::array<U8,2112>;
    U8 reply[5]{};
#include "NCardProgram.inc"
#endif
    bool readID(uint32_t &v) {
        U8 reply[4];
        if (!bus({0xd1,0x61,0x90},reply) || !bus({0xd1,0x51},reply) ||
            !bus({0xd0},reply)) return false;
        v=word(reply);
        return true;
    }
    bool select(unsigned row,bool spare) {
        // D1 55 needs five clocks after the command. A delay of one
        // followed by four bytes left this board on the previous row.
        U8 r[5];
        if (!bus({0xd1,0x61,0},r) ||
            !bus({0xd1,0x55,0,U8(spare?8:0),U8(row),U8(row>>8),U8(row>>16)},r,5) ||
            !bus({0xd1,0x61,0x30},r)) return false;
        for(unsigned i=0;i<128;i++) {
            if (!bus({0xc2,0x61,0x30},r)) return false;
            if ((word(r)&0x80808080u)==0x80808080u) return true;
        }
        return fail("NAND ready timeout.");
    }
    bool reset() {
        U8 b=0,reply=0;
        if (!request(9,&b,1,&reply,1) || reply!=1) return fail("Slot reset failed.");
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        return true;
    }
public:
    static unsigned pageCount(uint32_t id) {
        if (!std::memchr("\xec\xad\x2c\x98",id&255,4)) return 0;
        switch ((id>>8)&255) {
        case 0x74: case 0x79: case 0xc1: case 0xf1: return 65536;
        case 0x71: case 0xca: case 0xda: return 131072;
        case 0xcc: case 0xdc: return 262144;
        case 0xc3: case 0xd3: return 524288;
        case 0xc5: case 0xd5: return 1048576;
        default: return 0;
        }
    }
    unsigned erasePages() const { return (id&0x20000000) ? 128 : 64; }
    // The verified DSGB header contains the ASIC setup command. Old
    // headers without it use the equivalent command for their geometry.
    uint32_t setupWord() const {
        return setup==0x10430000 || setup==0x10830000 ? setup :
            (erasePages()==128 ? 0x10830000 : 0x10430000);
    }
    uint32_t id=0;
    unsigned pages=0;
    EeviReader()=default;
    EeviReader(const EeviReader &)=delete;
    EeviReader &operator=(const EeviReader &)=delete;
    ~EeviReader() {
#ifdef _WIN32
        if (fd!=INVALID_HANDLE_VALUE) CloseHandle(fd);
#else
        if (fd>=0) close(fd);
#endif
    }
    bool openPort(const char *port) {
#ifdef _WIN32
        if (_strnicmp(port,"COM",3) || !port[3] || std::strspn(port+3,"0123456789")!=std::strlen(port+3) || std::strlen(port)>8)
            return fail("Expected a COM port.");
        char name[20];
        std::snprintf(name,sizeof name,"\\\\.\\%s",port);
        fd=CreateFileA(name,GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
        if (fd==INVALID_HANDLE_VALUE) return fail("Cannot open COM port. Close other reader apps.");
        DCB dcb{};
        dcb.DCBlength=sizeof dcb;
        if (!GetCommState(fd,&dcb)) return fail("Cannot read serial state.");
        dcb.BaudRate=115200;dcb.ByteSize=8;dcb.Parity=NOPARITY;dcb.StopBits=ONESTOPBIT;
        dcb.fBinary=TRUE;dcb.fParity=FALSE;dcb.fOutxCtsFlow=dcb.fOutxDsrFlow=FALSE;
        dcb.fDtrControl=DTR_CONTROL_ENABLE;dcb.fRtsControl=RTS_CONTROL_ENABLE;
        dcb.fInX=dcb.fOutX=dcb.fAbortOnError=FALSE;
        COMMTIMEOUTS t={0,0,100,0,1500};
        if (!SetCommState(fd,&dcb) || !SetCommTimeouts(fd,&t) || !PurgeComm(fd,PURGE_RXCLEAR))
            return fail("Cannot configure COM port.");
#else
        fd=open(port,O_RDWR|O_NOCTTY|O_NONBLOCK|O_CLOEXEC);
        termios tty{};
        if (fd<0 || flock(fd,LOCK_EX|LOCK_NB) || tcgetattr(fd,&tty))
            return fail("Cannot open serial port exclusively.");
        cfmakeraw(&tty);tty.c_cflag|=CLOCAL|CREAD;
#ifdef CRTSCTS
        tty.c_cflag&=~CRTSCTS;
#endif
        cfsetispeed(&tty,B115200);cfsetospeed(&tty,B115200);
        if (tcsetattr(fd,TCSANOW,&tty) || tcflush(fd,TCIFLUSH)) return fail("Cannot configure serial port.");
#endif
        U8 info[77];
        if (!request(0,nullptr,0,info,77)) return false;
#ifdef NCARD_EEVI_SERVICE
        serviceBoard=!std::memcmp(info+61,"ECR01",5) && !info[52] && info[53]==7 && !info[54];
#endif
        std::fprintf(stderr,"EeviCart: %.16s firmware %u.%u.%u, cart %s\n",info+61,
                     info[52],info[53],info[54],info[51]?"inserted":"absent");
        if (std::memcmp(info+61,"ECR",3) && std::memcmp(info+61,"EeviCart",8))
            return fail("Unexpected reader model.");
        if (!info[52] && info[53]<7) return fail("Firmware 0.7 or newer required.");
        return info[51]==1 || fail("No cartridge inserted.");
    }
    bool probe() {
        if (!reset()) return false;
        attached=true;
        std::array<U8,8192> temp;
        if (!bus({0x9f},temp.data(),8192,5)) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (!bus({0x90},temp.data(),4,10) || !bus({0},temp.data(),512,0x22a)) return false;
        if (std::memcmp(temp.data()+12,"DSGB",4)) return fail("Not a DSGB cartridge.");
        std::array<U8,512> header;
        std::memcpy(header.data(),temp.data(),512);
        uint32_t again;
        if (!readID(id) || !readID(again)) return false;
        pages=pageCount(id);
        if (again!=id || !pages) return fail("Unsupported or unstable NAND ID.");
        if (!bus({0xd1,0x61,0xff},temp.data())) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        std::fprintf(stderr,"EeviCart: NAND %08X, %u MiB, %u pages/block\n",id,pages/512,erasePages());
        std::array<U8,2112> first, other, repeat;
        if (!readPage(0,first.data()) || !readPage(16,other.data()) || !readPage(0,repeat.data()))
            return false;
        if (first==other || first!=repeat || std::memcmp(first.data()+1024,header.data(),512))
            return fail("NAND addressing or header check failed.");
        setup=word(header.data()+8);
        // Cross-check a complete transfer against nrioTool's separate
        // main and spare read sequence on both boot and table pages.
        for (unsigned row:{0u,16u}) {
            if (!readSplit(row,repeat.data()) || repeat!=(row?other:first))
                return fail("Page verification failed.");
        }
        return true;
    }
    bool readPage(unsigned row,U8 *out) {
        return attached && !failed && row<pages && select(row,false) && bus({0xd0},out,2112);
    }
private:
#ifdef NCARD_EEVI_SERVICE
#include "NCardService.inc"
#endif
    bool readSplit(unsigned row,U8 *out) {
        if (failed || row>=pages || !select(row,false)) return false;
        U8 scratch[4];
        for (unsigned i=0;i<4;i++) {
            if (!bus({0xd1,0x61,5},scratch) || !bus({0xd1,0x52,0,U8(2*i)},scratch,4,1) ||
                !bus({0xd1,0x61,0xe0},scratch) || !bus({0xd0,0,0xe0},out+512*i,512))
                return false;
        }
        if (!select(row,true)) return false;
        for (unsigned i=0;i<64;i+=4)
            if (!bus({0xd0,0,0x30},out+2048+i)) return false;
        return true;
    }
};
}
