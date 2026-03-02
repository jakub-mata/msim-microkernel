#include "mm/heap-init-helpers.h"
#include <adt/list.h>
#include <lib/print.h>
#include <mm/heap.h>
#include <types.h>

#define WRITE_CONSTANT 0xDEADBEEF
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
    if (size == 0)
        return 2;
    heap_header_t first_header;
    heap_header_init(&first_header);
    first_header.size = size;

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