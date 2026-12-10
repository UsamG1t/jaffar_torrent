#define _POSIX_C_SOURCE 200809L
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern void RAID0_READ(char *buf, int RAID0[4], unsigned start_byte, unsigned count);

enum { RECORD_SIZE = 256, TOTAL_BYTES = 4 * 3 * RECORD_SIZE };

static void check(int disks[4], unsigned start, unsigned count)
{
    unsigned char *buf = malloc(count + 2);
    if (!buf) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    memset(buf, 0xa5, count + 2);

    for (int i = 0; i < 4; ++i) {
        if (lseek(disks[i], 37 + i, SEEK_SET) < 0) {
            perror("lseek");
            exit(EXIT_FAILURE);
        }
    }
    RAID0_READ((char *)buf + 1, disks, start, count);

    if (buf[0] != 0xa5 || buf[count + 1] != 0xa5) {
        fputs("RAID0_READ wrote outside the requested buffer\n", stderr);
        exit(EXIT_FAILURE);
    }
    for (unsigned i = 0; i < count; ++i) {
        unsigned pos = start + i;
        unsigned char expected = 53 * (pos / RECORD_SIZE) + 7 * (pos % RECORD_SIZE);
        if (buf[i + 1] != expected) {
            fprintf(stderr, "byte %u: expected %02x, got %02x\n",
                    pos, (unsigned)expected, (unsigned)buf[i + 1]);
            exit(EXIT_FAILURE);
        }
    }
    free(buf);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s raid0\n", argv[0]);
        return EXIT_FAILURE;
    }

    int disks[4];
    for (int i = 0; i < 4; ++i) {
        size_t length = strlen(argv[1]) + sizeof "/disk0.bin";
        char path[length];
        snprintf(path, length, "%s/disk%d.bin", argv[1], i);
        disks[i] = open(path, O_RDONLY);
        if (disks[i] < 0) {
            perror(path);
            return EXIT_FAILURE;
        }
    }

    check(disks, 261, 11);
    check(disks, 254, 4);
    check(disks, 1023, 3);
    check(disks, 229, 1450);
    check(disks, TOTAL_BYTES - 1, 1);
    check(disks, 0, TOTAL_BYTES);
    check(disks, TOTAL_BYTES, 0);

    for (int i = 0; i < 4; ++i)
        close(disks[i]);
    puts("OK");
}
