#include "train01.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

extern void restore_filesize(struct dinode *di);

enum { BLOCK_SIZE = 512, POINTERS = 128, MAX_TABLES = 140 };

static unsigned char tables[MAX_TABLES][BLOCK_SIZE];
static unsigned used_tables;
static uint32_t next_data;

_Static_assert(sizeof(struct dinode) == 64, "unexpected inode size");

const char *get_block(uint32_t block_number)
{
    static const char data[BLOCK_SIZE];
    if (block_number >= 0x11000000u) {
        unsigned i = block_number - 0x11000000u;
        assert(i < used_tables);
        return (const char *)tables[i];
    }
    if (block_number >= 0x010000u) {
        unsigned i = block_number - 0x010000u;
        assert(i < used_tables);
        return (const char *)tables[i];
    }
    assert(block_number > 0 && block_number < next_data);
    return data;
}

static void store_le(unsigned char *dest, uint32_t number, unsigned bytes)
{
    for (unsigned i = 0; i < bytes; ++i) {
        dest[i] = number & 0xffu;
        number >>= 8;
    }
}

static uint32_t make_indirect(unsigned depth, unsigned count, uint32_t base)
{
    assert(used_tables < MAX_TABLES);
    unsigned table = used_tables++;
    unsigned per_entry = 1u << (7 * (depth - 1));

    for (unsigned i = 0; count > 0; ++i) {
        unsigned take = count < per_entry ? count : per_entry;
        uint32_t address = depth == 1
            ? next_data++
            : make_indirect(depth - 1, take, 0x11000000u);
        store_le(tables[table] + 4 * i, address, 4);
        count -= take;
    }
    return base + table;
}

static void check(unsigned count)
{
    struct dinode di = {
        .di_mode = 0100644, .di_nlink = 1, .di_uid = 42, .di_gid = 17,
        .di_size = -123, .di_gen = 7, .di_atime = 11, .di_mtime = 22, .di_ctime = 33
    };
    unsigned char *addresses = (unsigned char *)di.di_addr;
    memset(tables, 0, sizeof tables);
    used_tables = 0;
    next_data = 1;

    unsigned direct = count < 10 ? count : 10;
    for (unsigned i = 0; i < direct; ++i)
        store_le(addresses + 3 * i, next_data++, 3);

    unsigned left = count - direct;
    for (unsigned depth = 1, span = POINTERS; left > 0; ++depth, span *= POINTERS) {
        unsigned take = left < span ? left : span;
        uint32_t address = make_indirect(depth, take, 0x010000u);
        store_le(addresses + 3 * (9 + depth), address, 3);
        left -= take;
    }

    struct dinode expected = di;
    expected.di_size = count * BLOCK_SIZE;
    restore_filesize(&di);

    if (di.di_size != expected.di_size || memcmp(&di, &expected, sizeof di) != 0) {
        fprintf(stderr, "%u blocks: expected size %d, got %d, or other fields changed\n",
                count, expected.di_size, di.di_size);
        assert(0 && "restore_filesize failed");
    }
}

int main(void)
{
    const unsigned sizes[] = {0, 3, 10, 11, 138, 139, 16522, 16523};
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; ++i)
        check(sizes[i]);
    puts("OK");
}
