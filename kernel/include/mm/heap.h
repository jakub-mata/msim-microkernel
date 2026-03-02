// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#ifndef _MM_HEAP_H
#define _MM_HEAP_H

#include <adt/align.h>
#include <adt/list.h>
#include <types.h>

#define ALIGNMENT 16 // 2**4
#define MAGIC 0x42
#define WRITE_CONSTANT 0xDEADBEEF

typedef struct {
    uint8_t magic; // 1B
    bool is_free; // 1B
    // implicit 2B padding
    link_t link; // 8B
    size_t size; // 4B
} heap_header_t;

bool is_mem_available(uintptr_t mem_ptr);
void* kmalloc_firstfit(list_t* heap_blocks, size_t size);
int setup_first_header(list_t* heap_blocks, uintptr_t heap_start, uintptr_t heap_end);
void coalesce_free_blocks(heap_header_t* header);
void heap_init(void);
void* kmalloc(size_t size);
void kfree(void* ptr);

void heap_header_init(heap_header_t* header);

inline bool is_magic_valid(heap_header_t* h) { return h->magic == MAGIC; }

static inline void* get_header_payload(heap_header_t* h) {
    return ++h;
}

#endif