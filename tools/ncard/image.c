// Synthetic fixtures only. Uses the same FAT and ECC code as XuluDisk.
#include "format-native.inc"
#include <stdio.h>
#include <assert.h>
#include "output.h"
#ifdef NDEBUG
#error Build the fixture generator with assertions enabled
#endif
#include "../../src/NCardHeader.h"
static bool write_sectors(void *ctx, uint32_t pos, uint32_t count, const uint8_t *data)
{
    return !fseek(ctx, (long)pos * 512, SEEK_SET) && fwrite(data, 512, count, ctx) == count;
}
#include "seed.h"
#include "geometry.h"
int main(int argc, char **argv)
{
    if(argc==5 && !strcmp(argv[1],"geometry")) return geometry(argv[2],argv[3],argv[4]);
    unsigned slots[2];
    if (!bank_slots(slots)) return 2;
    if (argc==3 && !strcmp(argv[1],"bank-records")) {
        unsigned char db[16]={0};
        bank_records(db,slots);
        FILE *f=new_output(argv[2]);
        if (!f) return 2;
        bool ok=fwrite(db,1,sizeof db,f)==sizeof db;
        return fclose(f) || !ok ? 2 : 0;
    }
    if(argc<6) {fputs("Missing virtual cart arguments. See WINDOWS.md.\n",stderr);return 2;}
    unsigned mib = atoi(argv[1]), pages = atoi(argv[2]), cluster = atoi(argv[3]);
    assert((mib == 128 || mib == 256 || mib == 512 || mib == 1024 || mib == 2048) &&
           (pages == 64 || pages == 128) && (cluster == 16 || cluster == 32 || cluster == 64));
    unsigned erase = pages * PAGE, base = erase * 64, blocks = mib * 1024u * 1024u / erase - 64;
    static uint8_t bad[UDISK_FTL_BAD_BITMAP_BYTES], table[UDISK_FTL_TABLE_BYTES];
    // Relocate the block containing the boot sector to the last good slot.
    bool remap = getenv("NC_REMAP") && !strcmp(getenv("NC_REMAP"), "1");
    if (remap)
        bad[1] |= 0x80;
    uint32_t count;
    assert(udisk_prepare_physical_table(base, erase, blocks, bad, table, &count));
    if (!strcmp(argv[4], "fat"))
    {
        FILE *out = new_output(argv[5]);
        if (!out)
            return 2;
        if (fseek(out, (long)count * 512 - 1, SEEK_SET) || fputc(0, out) == EOF)
            return output_error(argv[5]);
        static uint8_t work[UDISK_FORMAT_WORKSPACE_BYTES];
        struct udisk_format_io io = {out, write_sectors};
        uint32_t start;
        assert(cluster != 64 ? udisk_format_aligned(cluster*2, &io, count, work, &start)
                             : udisk_format_volume(&io, count, work));
        if (argc > 6 && !seed(out, count, argc - 6, argv + 6, slots))
        {
            fclose(out);
            return output_error(argv[5]);
        }
        if (fclose(out))
            return output_error(argv[5]);
        return 0;
    }
    FILE *fat = fopen(argv[4], "rb");
    if (!fat)
    {
        perror(argv[4]);
        return 2;
    }
    assert(!fseek(fat, 0, SEEK_END) && ftell(fat) == (long)count * 512);
    // An allocated ROM may contain entire zero-filled erase blocks.
    // Give every block through the last used cluster a real mapping.
    rewind(fat);
    uint8_t b[512];
    assert(fread(b, 1, sizeof b, fat) == 512 && b[13] * 512 == cluster * 1024);
    unsigned reserved = b[14] + 256 * b[15], fatlen = b[22] + 256 * b[23];
    const bool wide = !fatlen && !word16(b+17);
    if (wide) {
        fatlen = word16(b+36) + 65536u * word16(b+38);
        if (cluster!=16 || !fatlen || fatlen>1024 || b[16]!=2 || word16(b+44)!=2 ||
            word16(b+46) || word16(b+40)) return 2;
    }
    unsigned first = reserved + fatlen * b[16] + (b[17] + 256 * b[18] + 15) / 16;
    unsigned clusters = (ncard_volume_limit(b,count) - first) / b[13], end = first;
    if ((clusters>=65525)!=wide || (wide && (clusters+2)>fatlen*128)) return 2;
    unsigned char *links = malloc(fatlen * 512);
    assert(links && !fseek(fat, reserved * 512, SEEK_SET) && fread(links, 512, fatlen, fat) == fatlen);
    for (unsigned i = 2; i < clusters + 2; i++)
    {
        unsigned pos = clusters < 4085 ? i * 3 / 2 : i * (wide ? 4 : 2);
        assert(pos + 1 < fatlen * 512);
        unsigned v = links[pos] + 256 * links[pos + 1];
        if (wide) v |= ((unsigned)word16(links+pos+2)&0xfff)<<16;
        if (clusters < 4085)
            v = (i & 1) ? v >> 4 : v & 4095;
        if (v)
            end = first + (i - 1) * b[13];
    }
    free(links);
    FILE *out = new_output(argv[5]);
    if (!out)
        return 2;
    // Optional replay of the eight reserved banks from the host lab.
    // This generates a new synthetic image and never updates its source.
    const char *window_path = getenv("NC_BANK_WINDOW");
    FILE *window = NULL;
    if (window_path && *window_path)
    {
        window = fopen(window_path, "rb");
        if (!window || fseek(window, 0, SEEK_END) || ftell(window) != 1024 * RECORD)
        {
            fprintf(stderr, "Expected 1024 interleaved bank pages in %s.\n", window_path);
            return 2;
        }
        rewind(window);
    }
    static uint8_t raw[128 * RECORD], logical[128 * PAGE];
    for (unsigned block = 0; block < blocks + 64; block++)
    {
        memset(raw, 255, pages * RECORD);
        if (block == 0)
        {
            ncard_lab_header(raw + 1024, pages);
            // Synthetic direct route for the lab installer's six 128 KiB
            // allocations. Stock profiles instead supply a private block 0.
            for (unsigned i = 0; i < 48; ++i)
            {
                uint32_t address = 0x80000 + i * 0x4000;
                memcpy(raw + 16 * RECORD + 4 * i, &address, 4);
            }
            const char *prefix = getenv("NC_BLOCK0");
            const char *main_path = getenv("NC_MAIN");
            const char *spare_path = getenv("NC_SPARE");
            if (main_path || spare_path)
            {
                FILE *main_file = main_path ? fopen(main_path, "rb") : NULL;
                FILE *spare_file = spare_path ? fopen(spare_path, "rb") : NULL;
                if (!main_file || !spare_file)
                {
                    fputs("Cannot open the block-0 main.bin and spare.bin pair.\n", stderr);
                    return 2;
                }
                for (unsigned i = 0; i < pages; ++i)
                {
                    if (fread(raw + i * RECORD, 1, PAGE, main_file) != PAGE ||
                        fread(raw + i * RECORD + PAGE, 1, 64, spare_file) != 64)
                    {
                        fputs("Block-0 capture is shorter than the selected geometry.\n", stderr);
                        return 2;
                    }
                }
                if (fgetc(main_file) != EOF || fgetc(spare_file) != EOF || ferror(main_file) ||
                    ferror(spare_file))
                {
                    fputs("Block-0 capture does not match the selected geometry.\n", stderr);
                    return 2;
                }
                fclose(main_file);
                fclose(spare_file);
            }
            else if (prefix && *prefix)
            {
                FILE *block0 = fopen(prefix, "rb");
                assert(block0 && fread(raw, RECORD, pages, block0) == pages);
                assert(fgetc(block0) == EOF && !ferror(block0));
                fclose(block0);
            }
        }
        else if (window && block * erase >= 0x400000 && block * erase < 0x600000)
        {
            if (fread(raw, RECORD, pages, window) != pages)
            {
                fprintf(stderr, "Cannot read bank fixture %s.\n", window_path);
                return 2;
            }
        }
        else if (getenv("NC_BANKS") && ((block*erase)/0x40000 == 16+slots[0] ||
                                       (block*erase)/0x40000 == 16+slots[1]))
        {
            for (unsigned j = 0; j < pages; j++)
                build_record(raw + j * RECORD, NULL, 0, 0);
        }
        else if (block == 64 - 1048576 / erase)
        {
            for (unsigned j = 0; j < sizeof(table) / PAGE; j++)
                build_record(raw + j * RECORD, table + j * PAGE, PAGE, 0xab);
        }
        else if (block >= 64 && (!remap || block != 79))
        {
            unsigned slot = remap && block == blocks + 63 ? 15 : block - 64;
            unsigned marker = slot % 64;
            int64_t lba = ((int64_t)slot / 64 * 62 + marker) * pages * 4 - 62 * pages;
            if (marker < 62 && lba + (int64_t)pages * 4 > 0 && lba < end)
            {
                unsigned skip = lba < 0 ? -lba : 0, take = pages * 4 - skip;
                if (lba + skip + take > count)
                    take = count - (lba + skip);
                memset(logical, 255, erase);
                assert(!fseek(fat, (lba + skip) * 512, SEEK_SET));
                assert(fread(logical + skip * 512, 512, take, fat) == take);
                for (unsigned j = 0; j < pages; j++)
                    build_record(raw + j * RECORD, logical + j * PAGE, PAGE, marker);
            }
        }
        if (fwrite(raw, RECORD, pages, out) != pages)
            return output_error(argv[5]);
    }
    if (fclose(out))
        return output_error(argv[5]);
    if (window) fclose(window);
    fclose(fat);
    return 0;
}
