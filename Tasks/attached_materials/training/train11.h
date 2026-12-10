#ifndef TRAIN11_H
#define TRAIN11_H

typedef struct page_table {
    unsigned long pid;
    unsigned VP;
} PageTable;

typedef struct segment_table {
    unsigned seg_size;
    PageTable *PageTable;
} SegStruct;

unsigned page_hash(unsigned long pid, unsigned vp);

#endif
