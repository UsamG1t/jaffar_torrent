#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef TEST_RAID5
extern void RAID5_WRITE(char *buf, unsigned start_block, unsigned count,
                        char *disk0, char *disk1, char *disk2, char *disk3);
#define WRITE_DATA RAID5_WRITE
#else
extern void RAID4_WRITE(char *buf, unsigned start_block, unsigned count,
                        char *disk0, char *disk1, char *disk2, char *disk3);
#define WRITE_DATA RAID4_WRITE
#endif

enum { DISK_SIZE = 1024, MAX_COUNT = 3 * DISK_SIZE };

static int read_disk(const char *path, unsigned char *bytes)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        perror(path);
        return 0;
    }
    int ok = fread(bytes, 1, DISK_SIZE, file) == DISK_SIZE
             && fgetc(file) == EOF && !ferror(file);
    if (fclose(file) != 0)
        ok = 0;
    if (!ok)
        fprintf(stderr, "%s: cannot read exactly %d bytes\n", path, DISK_SIZE);
    return ok;
}

static int write_disk(const char *path, const unsigned char *bytes)
{
    FILE *file = fopen(path, "wb");
    if (!file) {
        perror(path);
        return 0;
    }
    int ok = fwrite(bytes, 1, DISK_SIZE, file) == DISK_SIZE;
    if (fclose(file) != 0)
        ok = 0;
    if (!ok)
        fprintf(stderr, "%s: cannot write the disk image\n", path);
    return ok;
}

static int check(char paths[4][64], FILE *results,
                 unsigned block, unsigned count, unsigned seed)
{
    unsigned char data[MAX_COUNT + 1];
    for (unsigned i = 0; i < count; ++i)
        data[i] = seed + 19 * i;
    data[count] = 0;
    WRITE_DATA((char *)data, block, count, paths[0], paths[1], paths[2], paths[3]);
    for (unsigned i = 0; i < 4; ++i) {
        unsigned char expected[DISK_SIZE];
        unsigned char actual[DISK_SIZE];
        if (fread(expected, 1, sizeof expected, results) != sizeof expected) {
            fputs("expected.bin: missing expected disk contents\n", stderr);
            return 0;
        }
        if (!read_disk(paths[i], actual))
            return 0;
        if (memcmp(actual, expected, sizeof actual) != 0) {
            fprintf(stderr, "record %u, %u bytes: contents differ on disk %u\n",
                    block, count, i);
            return 0;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s directory-with-disk-images\n", argv[0]);
        return EXIT_FAILURE;
    }

    unsigned char initial[4][DISK_SIZE];
    for (unsigned i = 0; i < 4; ++i) {
        char source[strlen(argv[1]) + sizeof "/disk0.bin"];
        snprintf(source, sizeof source, "%s/disk%u.bin", argv[1], i);
        if (!read_disk(source, initial[i]))
            return EXIT_FAILURE;
    }

    char results_path[strlen(argv[1]) + sizeof "/expected.bin"];
    snprintf(results_path, sizeof results_path, "%s/expected.bin", argv[1]);
    FILE *results = fopen(results_path, "rb");
    if (!results) {
        perror(results_path);
        return EXIT_FAILURE;
    }

    char temp[] = "/tmp/train03.XXXXXX";
    if (!mkdtemp(temp)) {
        perror("mkdtemp");
        fclose(results);
        return EXIT_FAILURE;
    }
    char paths[4][64];
    int ok = 1;
    for (unsigned i = 0; i < 4; ++i) {
        snprintf(paths[i], sizeof paths[i], "%s/disk%u.bin", temp, i);
        if (!write_disk(paths[i], initial[i]))
            ok = 0;
    }

    const struct {
        unsigned block, count;
    } cases[] = {
        {0, 0}, {0, 1}, {4, 255}, {5, 256}, {5, 257}, {3, 768},
        {2, 1450}, {11, 256}, {0, MAX_COUNT}, {4, 511}, {11, 0}
    };
    for (unsigned i = 0; ok && i < sizeof cases / sizeof cases[0]; ++i)
        ok = check(paths, results, cases[i].block, cases[i].count, 173 + 41 * i);
    if (ok && (fgetc(results) != EOF || ferror(results))) {
        fputs("expected.bin: unexpected trailing data or read error\n", stderr);
        ok = 0;
    }
    fclose(results);

    for (unsigned i = 0; i < 4; ++i)
        unlink(paths[i]);
    rmdir(temp);
    if (!ok)
        return EXIT_FAILURE;
    puts("OK");
}
