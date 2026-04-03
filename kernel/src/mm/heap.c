// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

// #include "bump-pointer.c"
// #include "first-fit.c"
// #include "heap-init-helpers.c"
#include <adt/align.h>
#include <adt/list.h>
#include <exc.h>
#include <lib/print.h>
#include <mm/frame.h>
#include <mm/heap.h>
#include <mm/self.h>
#include <types.h>
// #include "mm/first-fit.h"
// #include "mm/heap-init-helpers.h"

static uintptr_t heap_start = 0;
static list_t heap_blocks;

// #define DEBUG_HEAP
/**
 * A function for finding out whether a given address pointed to
 * by mem_ptr is available == when written to, returns the written value.
 *
 * @param mem_ptr The memory address.
 * @return Bool indicating success status.
 */
bool is_mem_available(uintptr_t mem_ptr) {
#ifdef DEBUG_HEAP
    printk("At address: %p", mem_ptr);
#endif
    (*(volatile uint32_t*)mem_ptr) = WRITE_CONSTANT; // Write into memory
    uint32_t read_back = (*(uint32_t*)mem_ptr);
    return read_back == WRITE_CONSTANT;
}

/**
 * Helper to create the first block (header + footer) on the heap. This header contains
 * the known end of the heap.
 *
 * @param heap_size The start memory of the heap. Alligned to sizeof(heap_header_t).
 * @param heap_end The end memory of the heap. Alligened to sizeof(heap_header_t).
 * @retval Error code. Zero if successful.
 */
int setup_first_header(list_t* heap_blocks, uintptr_t heap_start, uintptr_t heap_end) {
    uintptr_t size = heap_end - heap_start;
    // if (size == 0)
    //     return 2;
    heap_header_t first_header;
    heap_header_init(&first_header);
    first_header.size = size - sizeof(heap_header_t);

    // Write header at the beginning of the heap
    (*(heap_header_t*)heap_start) = first_header;
    // Connect header to the heap_blocks list
    list_append(heap_blocks, &((heap_header_t*)heap_start)->link);

#ifdef DEBUG_HEAP
    puts("\n===== DEBUG - FIRST HEADER =====");
    printk("Sizeof header: %u\n", sizeof(heap_header_t));
    printk("Heap start: %x\n", heap_start);
    printk("List: %pL\n", heap_blocks);
    printk("First header: %pH", (heap_header_t*)heap_start);
    puts("================================\n");
#endif
    return 0;
}

inline static size_t total_block_size(size_t required) {
    return required + uintptr_align_up(sizeof(heap_header_t), ALIGNMENT);
}

/**
 * A block is 'available' when:
 *  - it is free
 *  - the magic has not been tampered with (memory corruption)
 *  - the available space is large enough to fit
 *      + the required size
 *      + the size of a new header when the block is split
 */
inline static bool is_block_available(heap_header_t* h, size_t required) {
    return h->is_free
            && is_magic_valid(h)
            && (h->size >= total_block_size(required));
}

inline static size_t calculate_split_block_size(heap_header_t* whole_block, size_t required) {
    // (original_block_size) - (size_of_first_header) - (size_of_first_header_payload)
    return whole_block->size - required;
}

/**
 * Splits a block into two, the first one meant for allocation.
 *
 * @param block The pointer to the free block.
 * @return Pointer to the first block's header
 */
static heap_header_t* split_free_block(heap_header_t* block, size_t required_size) {
    // Create and place a new header
    // heap_header_t* second_header_p = block + 1 + (required_size / sizeof(heap_header_t));
    heap_header_t* second_header_p = (heap_header_t*)((uint8_t*)block + sizeof(heap_header_t) + required_size);
    heap_header_init(second_header_p);
    second_header_p->size = block->size - required_size - sizeof(heap_header_t);
    // Relink
    list_insert(&block->link, &second_header_p->link);
    // Update original header
    block->size = required_size;
    block->is_free = false;
    return block;
}

/**
 * Implementation of the first-fit algorithm.
 */
void* kmalloc_firstfit(list_t* heap_blocks, size_t size) {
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

/** Helper init function for heap headers
 *
 *  If specific values are desired, they have to be set after.
 */
void heap_header_init(heap_header_t* header) {
    link_init(&header->link);
    header->size = 0;
    header->magic = MAGIC;
    header->is_free = true;
}

static inline size_t pick_heap_frames(size_t frame_total) {
    if (frame_total <= 16)
        return 4;
    else if (frame_total <= 64)
        return 16;
    else if (frame_total <= 256)
        return 32;
    else
        return 64;
}

/** Heap initialization.
 *
 * Called once during system boot.
 * Dynamic solution: heap allocates initial frames from frame allocator.
 */
void heap_init(void) {
    list_init(&heap_blocks);

    uintptr_t virt_addr;
    size_t heap_frames = pick_heap_frames(frame_available_count());
    errno_t err = frame_alloc(heap_frames, &virt_addr);
    assert(err == EOK && "Failed to allocate frames for heap");
    assert(is_mem_available(virt_addr));

    heap_start = virt_addr;
    uintptr_t heap_end = heap_start + (heap_frames * FRAME_SIZE);

    assert(setup_first_header(&heap_blocks, heap_start, heap_end) == 0);
}

/** Allocate size bytes on heap.
 *
 * The behavior when size is zero is not defined and none of the provided
 * tests will ever call kmalloc with 0 as the parameter. The implementation may
 * choose to return NULL or a unique pointer for such call (i.e., follow the
 * C standard). Note that causing a kernel panic or not checking for such
 * case at all is also a valid option.
 *
 * @param size Amount of memory to allocate.
 * @return Pointer to allocated memory.
 * @retval NULL Out of memory.
 */
void* kmalloc(size_t size) {
    size = size_align_up(size, ALIGNMENT);
    bool sip = interrupts_disable();
    void* alloc = kmalloc_firstfit(&heap_blocks, size);
    interrupts_restore(sip);
    return alloc;
}

/** Free memory previously allocated by kmalloc.
 *
 * The behavior when ptr is NULL is not defined and none of the provided
 * tests will ever call kfree with NULL as the parameter. Note that accepting
 * NULL as a parameter follows the C standard behavior, i.e. everything that
 * malloc can return can be passed to free. In the context of a kernel,
 * aborting the execution on receiving NULL is also an option as that might
 * signal an abnormal situation in a different module.
 *
 * @param ptr Pointer to memory to be freed.
 */

static heap_header_t* get_prev_header(heap_header_t* header) {
    if (header == NULL)
        return NULL;
    if (header->link.prev == NULL)
        return NULL;
    if (header->link.prev == &heap_blocks.head) {
        return NULL;
    }
    return list_item(header->link.prev, heap_header_t, link);
}

static heap_header_t* get_next_header(heap_header_t* header) {
    if (header == NULL)
        return NULL;
    if (header->link.next == NULL)
        return NULL;
    if (header->link.next == &heap_blocks.head) {
        return NULL;
    }
    return list_item(header->link.next, heap_header_t, link);
}

void coalesce_free_blocks(heap_header_t* header) {
    heap_header_t* next = get_next_header(header);
    if (next != NULL && next->is_free) {
        header->size += sizeof(heap_header_t) + next->size;
        list_remove(&next->link);
    }

    heap_header_t* prev = get_prev_header(header);
    if (prev != NULL && prev->is_free) {
        prev->size += sizeof(heap_header_t) + header->size;
        list_remove(&header->link);
    }
}

void kfree(void* ptr) {
    if (ptr == NULL)
        return;

    heap_header_t* header = (heap_header_t*)((uintptr_t)ptr - sizeof(heap_header_t));
    if (header->magic != MAGIC)
        return;

    bool sip = interrupts_disable();
    header->is_free = true;
    coalesce_free_blocks(header);
    interrupts_restore(sip);
}
