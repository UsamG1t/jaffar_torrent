#ifndef TRAIN01_H
#define TRAIN01_H

#include <stdint.h>

#define NADDR 13

struct dinode {
    uint16_t di_mode;
    int16_t  di_nlink;
    uint16_t di_uid;
    uint16_t di_gid;
    int32_t  di_size;
    char     di_addr[39];
    char     di_gen;
    int32_t  di_atime;
    int32_t  di_mtime;
    int32_t  di_ctime;
};

const char *get_block(uint32_t block_number);

#endif
