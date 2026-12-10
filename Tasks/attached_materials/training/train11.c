#define _POSIX_C_SOURCE 200809L
#include "train11.h"

#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern unsigned VA_to_PA(unsigned VA, SegStruct *SegTable);

enum { PAGE_SIZE = 8192, SEGMENTS = 12, FRAME_COUNT = 1u << 19 };
enum placement { MATCH, EMPTY, WRONG_PID, WRONG_VP };

static PageTable pages[FRAME_COUNT];
static PageTable empty_pages[FRAME_COUNT];

_Static_assert(UINT_MAX == 0xffffffffu, "unsigned must be 32 bits");

unsigned page_hash(unsigned long pid, unsigned vp)
{
    if (vp == 0x7fffu)
        return FRAME_COUNT - 1;
    return (31u * (unsigned)pid + vp) % FRAME_COUNT;
}

static int take_signal(const sigset_t *signals)
{
    const struct timespec now = {0, 0};
    int sig;
    do {
        sig = sigtimedwait(signals, NULL, &now);
    } while (sig < 0 && errno == EINTR);
    if (sig >= 0)
        return sig;
    if (errno == EAGAIN)
        return 0;
    perror("sigtimedwait");
    exit(EXIT_FAILURE);
}

static void check(const char *label, const sigset_t *signals, unsigned va,
                  unsigned size, enum placement placed, int expected_signal)
{
    pid_t child = fork();
    if (child < 0) {
        perror("fork");
        exit(EXIT_FAILURE);
    }
    if (child == 0) {
        unsigned long pid = (unsigned long)getpid();
        unsigned seg = va >> 28;
        unsigned vp = (va >> 13) & 0x7fffu;
        unsigned frame = page_hash(pid, vp);
        unsigned expected = frame * PAGE_SIZE + va % PAGE_SIZE;

        SegStruct segments[SEGMENTS];
        for (unsigned i = 0; i < SEGMENTS; ++i)
            segments[i] = (SegStruct){0x10000000u, empty_pages};
        if (seg < SEGMENTS)
            segments[seg] = (SegStruct){size, pages};
        if (placed != EMPTY)
            pages[frame] = (PageTable){pid + (placed == WRONG_PID), vp + (placed == WRONG_VP)};

        unsigned got = VA_to_PA(va, segments);
        if (expected_signal) {
            fprintf(stderr, "%s: function returned instead of exiting\n", label);
            _exit(2);
        }
        if (got != expected) {
            fprintf(stderr, "%s: expected %08x, got %08x\n", label, expected, got);
            _exit(3);
        }
        _exit(0);
    }

    int status;
    if (waitpid(child, &status, 0) < 0) {
        perror("waitpid");
        exit(EXIT_FAILURE);
    }
    int received = take_signal(signals);
    int extra = take_signal(signals);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || received != expected_signal || extra) {
        fprintf(stderr, "%s: expected exit 0 and signal %d, got wait status %d and signals %d, %d\n",
                label, expected_signal, status, received, extra);
        exit(EXIT_FAILURE);
    }
}

int main(void)
{
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGUSR1);
    sigaddset(&signals, SIGUSR2);
    if (sigprocmask(SIG_BLOCK, &signals, NULL) < 0) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    check("first page", &signals, 0, PAGE_SIZE, MATCH, 0);
    check("translated address", &signals, 0x3000e03fu, 65536, MATCH, 0);
    check("exact segment limit", &signals, 0x3000e03fu, 57407, MATCH, 0);
    check("last segment and frame", &signals, 0xbfffffffu, 0x0fffffffu, MATCH, 0);
    check("beyond segment limit", &signals, 0x3000e040u, 57407, EMPTY, SIGUSR1);
    check("segment number out of range", &signals, 0xc0000000u, 0, EMPTY, SIGUSR1);
    check("empty entry", &signals, 0x3000e03fu, 65536, EMPTY, SIGUSR2);
    check("wrong process", &signals, 0x3000e03fu, 65536, WRONG_PID, SIGUSR2);
    check("wrong virtual page", &signals, 0x3000e03fu, 65536, WRONG_VP, SIGUSR2);
    puts("OK");
}
