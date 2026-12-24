// SPDX-License-Identifier: GPL-3.0-or-later
// NRIOB01 fields written by nrioTool's sd-recovery.c. No anchor data or
// filesystem contents are inferred from this manifest.
static uint32_t get_le32(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}
static bool check_capture(const char *file, unsigned bytes, uint32_t expected)
{
    FILE *in = fopen(file, "rb");
    if (!in)
        return false;
    uint32_t crc = UINT32_MAX;
    for (unsigned i = 0; i < bytes; ++i)
    {
        int c = fgetc(in);
        if (c == EOF)
        {
            fclose(in);
            return false;
        }
        crc ^= c;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (crc & 1 ? 0xedb88320u : 0u);
    }
    bool ok = fgetc(in) == EOF && !ferror(in) && crc == expected;
    fclose(in);
    return ok;
}
static int geometry(const char *manifest, const char *main_path, const char *spare_path)
{
    unsigned char header[1048];
    FILE *in = fopen(manifest, "rb");
    if (!in)
    {
        perror(manifest);
        return 2;
    }
    bool valid = fread(header, 1, sizeof header, in) == sizeof header && fgetc(in) == EOF &&
                 !ferror(in) && !memcmp(header, "NRIOB01", 8);
    fclose(in);
    if (!valid)
    {
        fputs("Expected an nrioTool NRIOB01 backup.info.\n", stderr);
        return 2;
    }
    uint32_t id = get_le32(header + 8), pages = get_le32(header + 12);
    unsigned mib;
    switch ((id >> 8) & 255)
    {
    case 0x71:
    case 0xca:
    case 0xda:
        mib = 256;
        break;
    case 0xcc:
    case 0xdc:
        mib = 512;
        break;
    case 0xc3:
    case 0xd3:
        mib = 1024;
        break;
    case 0xc5:
    case 0xd5:
        mib = 2048;
        break;
    default:
        fputs("Unsupported NAND capacity for the FAT16 starter.\n", stderr);
        return 2;
    }
    if (pages != ((id & 0x20000000) ? 128u : 64u) || !memchr("\xec\xad\x2c\x98", id & 255, 4))
    {
        fputs("NAND ID and page geometry do not match.\n", stderr);
        return 2;
    }
    if (!check_capture(main_path, pages * 2048, get_le32(header + 16)) ||
        !check_capture(spare_path, pages * 64, get_le32(header + 20)))
    {
        fputs("Block 0 size or CRC mismatch. Use the matching main.bin, spare.bin and backup.info.\n",
              stderr);
        return 2;
    }
    printf("%u %u 0x%08x\n", mib, (unsigned)pages, (unsigned)id);
    return 0;
}
