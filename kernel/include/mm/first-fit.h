#ifndef _MM_FIRST_FIT_H
#define _MM_FIRST_FIT_H

#include <adt/align.h>
#include <adt/list.h>
#include <types.h>

/**
 * Implementation of the first-fit algorithm.
 */
inline void* kmalloc_firstfit(list_t* heap_blocks, size_t size) {
    if (list_is_empty(heap_blocks))
        return NULL;

    list_foreach(*heap_blocks, heap_header_t, link, block) {
        if (is_block_available(block, size)) {
#ifdef DEBUG_HEAP
            puts("\n===== DEBUG - NEW ALLOCATION =====");
            printk("\nPre: %pH", block);
#endif
            heap_header_t* allocated_header = split_free_block(block, size);
#ifdef DEBUG_HEAP
            printk("\nPost: %pH", allocated_header);
            printk("\nUpdated list: %pL\n", heap_blocks);
            puts("==================================\n");
#endif
            return get_header_payload(allocated_header);
        }
    }
    return NULL;
}

#endif