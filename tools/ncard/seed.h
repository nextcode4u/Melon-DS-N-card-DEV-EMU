// Seed a fresh synthetic FAT12, FAT16 or FAT32 volume without external filesystem tools.
#include <ctype.h>
#include "volume-limit.h"
// Slots are 256 KiB regions in the reserved 4-6 MiB window.
// Generate the database and the physical page layout from the same pair.
static bool bank_slots(unsigned slots[2])
{
    const char *pair = getenv("NC_BANK_PAIR");
    if (!pair) pair = "0,1";
    if (strlen(pair)!=3 || pair[1]!=',' || pair[0]<'0' || pair[0]>'7' ||
        pair[2]<'0' || pair[2]>'7' || pair[0]==pair[2]) {
        fputs("NC_BANK_PAIR needs two distinct slot numbers from 0 to 7, e.g. 3,5.\n",stderr);
        return false;
    }
    slots[0]=pair[0]-'0';
    slots[1]=pair[2]-'0';
    return true;
}

static void bank_records(unsigned char *db, const unsigned slots[2])
{
    for (unsigned i=0;i<2;i++) {
        db[8*i]=i+1;
        db[8*i+1]=0xab; db[8*i+2]=0xef; db[8*i+3]=0xfe;
        db[8*i+6]=0x40+4*slots[i];
    }
}

static unsigned word16(const unsigned char *p) { return p[0] + 256 * p[1]; }
static void entry(unsigned char *e, const char *name, unsigned attributes, unsigned start, unsigned size)
{
    memcpy(e, name, 11);
    e[11] = attributes;
    e[20] = start >> 16;
    e[21] = start >> 24;
    e[26] = start;
    e[27] = start >> 8;
    for (unsigned i = 0; i < 4; i++)
        e[28 + i] = size >> (8 * i);
}
static bool seed(FILE *out, unsigned count, int files, char **paths, const unsigned slots[2])
{
    unsigned char boot[512], dir[16384] = {0}, buf[65536];
    const char *stock = getenv("NC_BANKS");
    const char *cheats = getenv("NC_CHEATS");
    rewind(out);
    if (fread(boot, 1, 512, out) != 512 || (boot[13] != 32 && boot[13] != 64 && boot[13] != 128) ||
        boot[16] != 2)
        return false;
    const unsigned sectors = boot[13], clusterBytes = sectors * 512;
    bool wide = word16(boot + 17) == 0 && word16(boot + 22) == 0;
    if (wide ? (sectors!=32 || word16(boot+44)!=2) : word16(boot+17)<512) return false;
    unsigned reserved = word16(boot + 14), len = word16(boot + (wide?36:22)), root = reserved + len * 2,
             first = root + (word16(boot + 17) + 15) / 16;
    if (first>=count) return false;
    unsigned max = (ncard_volume_limit(boot,count) - first) / sectors + 2, next = 2;
    bool fat12=max<4087;
    unsigned bytes=fat12 ? (3*max+1)/2 : max*(wide?4:2);
    if (files<=0 || files>=511 || max<5 || (max>=65527)!=wide || bytes>len*512)
        return false;
    // Do not allocate reserved cluster numbers near the FAT12 boundary.
    if (fat12 && max>0xff0) max=0xff0;
    uint32_t *links = calloc(max, sizeof *links);
    if (!links)
        return false;
    const unsigned eof=wide?0x0fffffff:0xffff;
    links[0] = eof-7;
    links[1] = eof;
    if (wide) links[next++] = eof; // Root directory occupies cluster 2.
    entry(dir, (const char *)boot + (wide?71:43), 8, 0, 0);
    unsigned char sys[512] = {0};
    const unsigned sysLba=first+(next-2)*sectors;
    if (stock || cheats)
    {
        entry(dir + 32 * (files + 1), "DSYSTEM    ", 16, next, 0);
        entry(sys, ".          ", 16, next, 0);
        entry(sys + 32, "..         ", 16, 0, 0);
        links[next++] = eof;
    }
    if (stock)
    {
        entry(sys + 96, "SAVETYPESDB", 32, next, 16);
        unsigned char db[512] = {0};
        bank_records(db,slots);
        links[next++] = eof;
        if (!write_sectors(out, sysLba + sectors, 1, db))
            goto fail;
    }
    for (int n = cheats ? -2 : (stock ? -1 : 0); n < files; n++)
    {
        if (n == -1 && !stock) continue;
        const char *path = n == -2 ? cheats : n < 0 ? stock : paths[n];
        const char *name = n == -2 ? "USRCHEAT.DAT" : n < 0 ? "XMENU.BAK" : n ? path : "XMENU.DAT";
        unsigned char *e = n == -2 ? sys + (stock ? 128 : 64) : n < 0 ? sys + 64 : dir + 32 * (n + 1);
        for (const char *c = name; *c; c++)
            if (*c == '/' || *c == '\\')
                name = c + 1;
#ifdef NCARD_LAB
        if (n>0) {
            char key[32];
            snprintf(key,sizeof key,"NC_ALIAS_%d",n);
            const char* alias=getenv(key);
            if (alias && *alias) name=alias;
        }
#endif
        char shortname[11];
        memset(shortname, ' ', 11);
        const char *dot = strchr(name, '.');
        if (!dot || dot == name || dot - name > 8 || strlen(dot + 1) > 3 || !dot[1])
            goto badname;
        for (const char *c = name; *c; c++)
        {
            if (c == dot)
                continue;
            if (!isalnum((unsigned char)*c) && *c != '_' && *c != '-')
                goto badname;
            shortname[c < dot ? c - name : 7 + (c - dot)] = toupper((unsigned char)*c);
        }
        for (int j = 0; j < n; j++)
            if (!memcmp(shortname, dir + 32 * (j + 1), 11))
                goto badname;
        FILE *in = fopen(path, "rb");
        if (!in)
        {
            perror(path);
            goto fail;
        }
        long length = fseek(in, 0, SEEK_END) ? -1 : ftell(in);
        rewind(in);
        if (length < 0 || (!length && memcmp(shortname + 8, "4MB", 3)) ||
            (unsigned long)length > (max - next) * clusterBytes)
        {
            fprintf(stderr, "Empty, unreadable or too large for the virtual filesystem: %s\n", path);
            fclose(in);
            goto fail;
        }
        entry(e, shortname, 32, length ? next : 0, length);
        if (fseek(out, first * 512L + (next - 2) * clusterBytes, SEEK_SET))
        {
            fclose(in);
            goto fail;
        }
        while (length > 0)
        {
            size_t take = (unsigned long)length > clusterBytes ? clusterBytes : (unsigned long)length;
            if (fread(buf, 1, take, in) != take || fwrite(buf, 1, take, out) != take)
            {
                fclose(in);
                goto fail;
            }
            length -= take;
            links[next] = length ? next + 1 : eof;
            ++next;
        }
        fclose(in);
        continue;
    badname:
        fprintf(stderr, "Use unique DOS 8.3 names. Invalid or duplicate: %s\n", path);
        goto fail;
    }
    unsigned char *packed=calloc(len,512);
    if (!packed) goto fail;
    for (unsigned i=0; i<next; ++i)
    {
        unsigned offset=fat12 ? i+i/2 : (wide?4:2)*i;
        unsigned value=links[i];
        if (wide) {
            for (unsigned k=0;k<4;k++) packed[offset+k]=value>>(8*k);
        } else if (fat12 && (i&1)) {
            packed[offset]|=(value&15)<<4;
            packed[offset+1]=value>>4;
        } else {
            packed[offset]=value;
            packed[offset+1]=fat12 ? (value>>8)&15 : value>>8;
        }
    }
    if (wide) {
        unsigned char info[512];
        udisk_fat32_sector(boot,first,1,info);
        for (unsigned j=0;j<4;j++) {
            info[488+j]=(max-next)>>(8*j);
            info[492+j]=(next<max ? next : UINT32_MAX)>>(8*j);
        }
        if (!write_sectors(out,1,1,info) || !write_sectors(out,7,1,info)) {
            free(packed);
            goto fail;
        }
    }
    bool ok = (!(stock || cheats) || write_sectors(out, sysLba, 1, sys)) &&
              write_sectors(out, reserved, len, packed) &&
              write_sectors(out, reserved + len, len, packed) &&
              write_sectors(out, root, 32, dir);
    free(packed);
    free(links);
    return ok;
fail:
    free(links);
    return false;
}
