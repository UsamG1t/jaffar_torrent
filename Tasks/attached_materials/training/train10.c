#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

extern long long VA_to_PA(unsigned VA, unsigned **OuterTable);

_Static_assert(UINT_MAX == 0xffffffffu, "unsigned must be 32 bits");

static void check(unsigned va, unsigned **outer, long long expected)
{
    long long actual = VA_to_PA(va, outer);
    if (actual != expected) {
        fprintf(stderr, "VA %08x: expected %lld, got %lld\n", va, expected, actual);
        exit(EXIT_FAILURE);
    }
}

int main(void)
{
    static unsigned first[8192], fifth[8192], last[8192];
    unsigned *outer[128] = {[0] = first, [5] = fifth, [127] = last};
    first[0] = 0x00000001u;
    first[17] = 0x6789a001u;
    fifth[17] = 0x12345800u;
    fifth[18] = 0x12345801u;
    fifth[19] = 0x12345000u;
    fifth[20] = 0x12345fffu;
    fifth[21] = 0x12345047u;
    last[8191] = 0xfffff001u;

    check(0x00000000u, outer, 0);
    check(0x000112a3u, outer, 0x6789a2a3u);
    check(0x0a0112a3u, outer, 0x123452a3u);
    check(0x0a0122a3u, outer, -1);
    check(0x0a0132a3u, outer, -1);
    check(0x0a0142a3u, outer, -1);
    check(0x0a0152a3u, outer, -1);
    fifth[21] = 0x12345046u;
    check(0x0a0152a3u, outer, 0x123452a3u);
    check(0x0c0112a3u, outer, -1);
    check(0xffffffffu, outer, 0xffffffffu);
    puts("OK");
}
