// SPDX-License-Identifier: GPL-3.0-or-later
// Included only by the dedicated physical-media build of EeviReader.
friend class NCard;
friend struct NCardDrive;
bool storageOnly=false;
bool writable=false;
std::filesystem::path backup;
std::set<unsigned> captured;
using SaveImage=std::array<U8,262144>;

bool persist(const char* name,const void *data,size_t bytes) {
    auto path=(backup/name).string();
    FILE* file=std::fopen(path.c_str(),"wb");
    if (!file) return fail("Cannot create media backup.");
    bool ok=std::fwrite(data,1,bytes,file)==bytes && !std::fflush(file);
#ifdef _WIN32
    ok=ok && !_commit(_fileno(file));
#else
    ok=ok && !fsync(fileno(file));
#endif
    if (std::fclose(file) || !ok) return fail("Cannot flush media backup.");
    file=std::fopen(path.c_str(),"rb");
    if (!file) return fail("Cannot reopen media backup.");
    std::vector<U8> verify(bytes);
    ok=std::fread(verify.data(),1,bytes,file)==bytes &&
        !std::memcmp(data,verify.data(),bytes) && std::fgetc(file)==EOF && !std::ferror(file);
    return (!std::fclose(file) && ok) || fail("Backup verification failed.");
}
bool spiRead(unsigned offset,U8* dst,unsigned length) {
    U8 param[10]={};
    put(param,offset);
    put(param+4,length);
    return request(0x31,param,10,dst,length);
}
bool selectSave(bool large) {
    return bus({0xc1,11,U8(large?0x74:0x6b)},reply) &&
           bus({0xc1,12,U8(large?0x33:0x20)},reply);
}
bool sample(SaveImage& data) {
    if (!selectSave(true)) return false;
    for (unsigned i=0;i<data.size();i+=8192)
        if (!spiRead(i,data.data()+i,8192)) return false;
    return selectSave(false);
}
bool newBackup() {
    std::error_code ec;
    for (unsigned i=1;;i++) {
        backup="EeviBackup-"+std::to_string(i);
        if (std::filesystem::create_directory(backup,ec)) break;
        if (ec || i==10000) return fail("Cannot create a fresh backup directory.");
    }
    return true;
}
// Explorer uses the already probed NAND interface. It never switches save
// banks, assumes a save size or enables firmware and SPI writes.
bool checkTransport(bool write) {
    if (!serviceBoard || !attached || failed || !pages)
        return fail("An initialized ECR01 reader is required.");
    if (write && !writeProtocol)
        return fail("Writes require ECR01 firmware 0.7.x. Use snapshot mode for reads.");
    // The documented test pattern exercises the maximum SPI reply size
    // without sending a command to the cartridge.
    U8 query[20]={};
    std::array<U8,8192> data;
    put(query+16,data.size());
    if (!request(1,query,sizeof query,data.data(),data.size())) return false;
    for (unsigned i=0;i<data.size();++i)
        if (data[i]!=U8(i/3)) return fail("EeviCart transport test failed. No writes.");
    return true;
}
bool beginStorage() {
    if (!checkTransport(true)) return false;
    if (!newBackup()) return false;
    storageOnly=true;
    writable=true;
    std::fprintf(stderr,"EeviCart: NAND block backups in %s\n",backup.string().c_str());
    return true;
}
bool beginService(SaveImage& data,bool write) {
    if (!checkTransport(write)) return false;
    if (!bus({0x66},reply) || !bus({0xc1,13,0x21},reply) ||
        !bus({0xc1,15,0xb0},reply) || !bus({0xc1,16,U8(setupWord()>>16)},reply) ||
        !selectSave(false)) return fail("Cartridge initialization failed.");
    // Discard the first read after a mode switch. Require two full matches.
    auto again=std::make_unique<SaveImage>();
    if (!sample(data) || !sample(data) || !sample(*again) || data!=*again)
        return fail("Unstable physical SRAM. No writes.");
    // Independently check the save window over the parallel bus.
    if (!bus({0xc1,13},reply)) return false;
    for (unsigned i=0;i<data.size();i+=256) {
        U8 block[512];
        if (!bus({0,8,U8(i>>15),U8(i>>7)},block,512)) return false;
        for (unsigned j=0;j<256;j++) if (data[i+j]!=block[2*j]) return fail("SRAM window mismatch.");
    }
    if (!bus({0xc1,13,0x21},reply)) return false;
    if (!newBackup()) return false;
    if (!persist("sram.bin",data.data(),data.size())) return false;
    std::fprintf(stderr,"EeviCart: verified physical SRAM in %s\n",backup.string().c_str());
    writable=write;
    return true;
}
bool writeSave(const SaveImage& old,unsigned offset,const U8* data,unsigned len) {
    if (storageOnly || !writable || failed || offset>=old.size() || len>old.size()-offset) return false;
    if (!std::memcmp(old.data()+offset,data,len)) return true;
    if (!selectSave(true)) return false;
    while (len) {
        unsigned base=offset&~127u;
        unsigned n=std::min(len,128-(offset-base));
        U8 frame[139]{},check[128];
        put(frame,base);put(frame+4,128);frame[8]=3;frame[9]=128;
        if (!spiRead(base,check,128) || std::memcmp(check,old.data()+base,128))
            return fail("Save changed outside the emulator.");
        std::memcpy(frame+11,check,128);
        std::memcpy(frame+11+offset-base,data,n);
        // ECR01 0.7.0 can return 0 after a successful 24-bit write.
        if (!request(0x41,frame,sizeof frame,reply,1) || reply[0]>1 ||
            !spiRead(base,check,128) || std::memcmp(check,frame+11,128))
            return fail("Physical save write not verified.");
        offset+=n;data+=n;len-=n;
    }
    return selectSave(false);
}
bool commit(unsigned row,const Page* data) {
    // Never touch the primary loader, its maps or reserved service area.
    const unsigned block=erasePages();
    const unsigned base=row-row%block;
    const unsigned dataStart=64*block;
    // Firmware and game-map windows use byte offsets. The FTL table
    // occupies the last MiB before the geometry-dependent data area.
    const bool serviceRegion=(base>=0x100 && base<0x280) ||
                             (base>=0x600 && base<0x800) || base>=dataStart-512;
    if (!writable || failed || row>=pages || (!data && row!=base) ||
        (storageOnly ? base<dataStart : !serviceRegion))
        return fail("Protected NAND range. Stopping.");
    Page check{};
    if (!captured.count(base)) {
        std::vector<Page> original(block);
        for (unsigned i=0;i<block;i++)
            if (!readPage(base+i,original[i].data())) return false;
        for (unsigned i=0;i<block;i++)
            if (!readPage(base+i,check.data()) || original[i]!=check)
                return fail("Unstable NAND block. Stopping.");
        char name[40];
        std::snprintf(name,sizeof name,"block-%08X.bin",base*2048);
        if (!persist(name,original.data(),original.size()*sizeof(Page))) return false;
        captured.insert(base);
        std::fprintf(stderr,"EeviCart: backed up %s before writing\n",name);
    }
    if (data) {
        if (!readPage(row,check.data())) return false;
        if (check==*data) return true;
        for (unsigned i=0;i<check.size();i++)
            if ((check[i]&(*data)[i])!=(*data)[i]) return fail("NAND page changed.");
        return (program(row,*data) && readPage(row,check.data()) && check==*data)
            || fail("Program readback failed.");
    }
    if (!erase(base)) return fail("Erase failed.");
    Page blank;blank.fill(255);
    for (unsigned i=0;i<block;i++)
        if (!readPage(base+i,check.data()) || check!=blank) return fail("Erase readback failed.");
    return true;
}
