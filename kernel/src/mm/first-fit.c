#include "mm/first-fit.h"
#include <adt/align.h>
#include <mm/heap.h>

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