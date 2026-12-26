// SPDX-License-Identifier: GPL-3.0-or-later
// Use the project's host filesystem shims, replacing only their RAM NAND.
#include "bank-setup.c"
extern unsigned open_cart(const char *, const char *, const char *);
extern void reopen_cart(void);
extern bool read_page(unsigned, uint8_t *, uint8_t *);
extern bool erase_block(unsigned);
extern bool program_page(unsigned, const uint8_t *, const uint8_t *);
static unsigned writable = 0x480000, span = BANK_BYTES;
static bool erase_spare(unsigned at)
{
    assert(at - writable < span);
    ++writes;
    return erase_block(at);
}
static bool program_spare(unsigned at, const uint8_t *data, const uint8_t *oob)
{
    assert(at - writable < span);
    ++writes;
    return program_page(at, data, oob);
}
static uint8_t input[BANK_SAVE_BYTES], before[SETUP_REGION], after[SETUP_REGION];
static void capture(uint8_t *raw)
{
    for (unsigned p = 0; p < 8 * 128; p++, raw += SETUP_PAGE)
        assert(read_page(BANK_FIRST + p * BANK_PAGE, raw, raw + BANK_PAGE));
}
static void check(const char *msg)
{
    if (msg)
    {
        fprintf(stderr, "Recovery stopped: %s\n", msg);
        exit(1);
    }
}
int main(int argc, char **argv)
{
    assert(argc == 6);
    unsigned pages = open_cart(argv[1], argv[2], argv[3]);
    device = (struct bank_device){pages,     pages << 17, (pages << 17) - 0x100000,
                                  read_page, erase_spare, program_spare};
    if (!strcmp(argv[5], "provision"))
    {
        size = read_file(argv[4], starter, sizeof starter);
        assert(size && size % 8 == 0);
        capture(before);
        check(bank_inspect(&device, &job, NULL));
        writable = BANK_FIRST;
        span = BANK_SAVE_BYTES;
        assert(!writes && job.plan.pair.addr[0] == writable &&
               job.plan.pair.addr[1] == writable + BANK_BYTES);
        assert(bank_backup(&job));
        check(bank_install(&device, &job, NULL));
        assert(writes);
        reopen_cart();
        assert(bank_verify_install(&device, &job));
        capture(after);
        assert(!memcmp(before + 2 * SETUP_BANK, after + 2 * SETUP_BANK, 6 * SETUP_BANK));
        expect("sd:/BANK000/WINDOW.BIN", before, SETUP_REGION);
        unsigned prior = writes;
        assert(strstr(inspect(), "ECC verified"));
        assert(bank_install(&device, &job, NULL) && prior == writes);
        bank_job_free(&job);
        printf("PASS %u pages/block, provisioned, reopened, ECC verified, repeat wrote nothing\n", pages);
        return 0;
    }
    assert(read_file(argv[4], input, sizeof input) == sizeof input);
    // A real save, including unequal halves, makes peer-copy errors visible.
    assert(memcmp(input, input + BANK_BYTES, BANK_BYTES));
    if (!strcmp(argv[5], "seed"))
    {
        for (unsigned at = 0; at < BANK_SAVE_BYTES; at += pages * BANK_PAGE)
            assert(erase_block(BANK_FIRST + at));
        for (unsigned off = 0; off < BANK_SAVE_BYTES; off += BANK_PAGE)
        {
            uint8_t spare[64], data[BANK_PAGE];
            memcpy(data, input + off, sizeof data);
            memset(spare, 255, sizeof spare);
            spare[0] = spare[2] = 85;
            spare[1] = spare[3] = 170;
            spare[7] = spare[11] = spare[15] = 0;
            for (unsigned i = 0; i < 64; i += 16)
            {
                udisk_payload_ecc(data + i * 32, spare + i + 4);
                memcpy(spare + i + 8, spare + i + 4, 3);
                memcpy(spare + i + 12, spare + i + 4, 3);
            }
            if (off == BANK_BYTES + 7 * BANK_PAGE)
                data[1891] ^= 8;
            assert(program_page(BANK_FIRST + off, data, spare));
        }
        puts("Seeded one bad bit at 0x443f63 with unchanged ECC");
        return 0;
    }
    bool reject = !strcmp(argv[5], "reject");
    assert(reject || !strcmp(argv[5], "move"));
    capture(before);
    struct bank_move move = {0};
    assert(inspect());
    check(bank_move_plan(&device, &job, &move, NULL));
    assert(!writes && move.index == 1 && move.faults == 1 && job.plan.pair.addr[1] == 0x480000);
    assert(!memcmp(job.pattern, input + BANK_BYTES, BANK_BYTES));
    assert(bank_move_backup(&job, &move));
    const char *result = bank_move_install(&device, &job, &move, NULL);
    if (reject)
    {
        assert(result && !strcmp(result, "Spare failed. Original kept.") && writes);
        reopen_cart();
        capture(after);
        assert(!memcmp(before, after, 2 * SETUP_BANK));
        assert(!memcmp(before + 3 * SETUP_BANK, after + 3 * SETUP_BANK, 5 * SETUP_BANK));
        expect("sd:/BANK000/WINDOW.BIN", before, SETUP_REGION);
        printf("PASS spare rejected after %u writes, original banks and backup exact\n", writes);
        bank_job_free(&job);
        free(move.updated);
        free(move.overlay);
        return 0;
    }
    check(result);
    reopen_cart();
    assert(bank_move_verify(&device, &job, &move));
    capture(after);
    assert(!memcmp(before, after, 2 * SETUP_BANK));
    assert(!memcmp(before + 3 * SETUP_BANK, after + 3 * SETUP_BANK, 5 * SETUP_BANK));
    for (unsigned i = 0; i < 2; i++)
    {
        assert(bank_read(&device, &job.plan.pair, i, job.work) == BANK_DATA);
        assert(!memcmp(job.work, input + i * BANK_BYTES, BANK_BYTES));
    }
    expect("sd:/BANK000/WINDOW.BIN", before, SETUP_REGION);
    put("moved.raw", after, sizeof after);
    printf("PASS bank 2 00440000 -> 00480000, %u virtual writes, both halves exact after reopen, "
           "original NAND banks and backup verified\n",
           writes);
    bank_job_free(&job);
    free(move.updated);
    free(move.overlay);
}
