// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <adt/align.h>
#include <adt/list.h>
#include <exc.h>
#include <mm/as-helper.h>
#include <mm/as.h>
#include <mm/frame.h>
#include <mm/heap-userspace.h>
#include <mm/heap.h>
#include <mm/self.h>
#include <proc/process.h>

void as_heap_init(as_t* as, size_t size) {
    // set size to 0 and wait for malloc to resize heap dynamically
    as->userspace_heap_start = USER_HEAP_START;
    assert(USER_HEAP_START % PAGE_SIZE == 0);
    as->userspace_heap_end = USER_HEAP_START;
    as->userspace_heap_limit = (uintptr_t)size;
    list_init(&as->userspace_heap_blocks);
    assert(setup_first_header(&as->userspace_heap_blocks, as->userspace_heap_start, as->userspace_heap_start) == 0);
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
void* as_malloc(size_t size) {
    thread_t* t = thread_get_current();
    if (!t || !t->as || size == 0)
        return NULL;

    size = size_align_up(size, ALIGNMENT);
    void* alloc = kmalloc_firstfit(&t->as->userspace_heap_blocks, size);
    if (alloc)
        return alloc;

    heap_header_t* last_header = list_last_item(&t->as->userspace_heap_blocks, heap_header_t, link);
    size_t grow = size_align_up(size + sizeof(heap_header_t) - last_header->size, PAGE_SIZE);
    size_t pages = grow / PAGE_SIZE;

    uintptr_t old_end = t->as->userspace_heap_end;
    uintptr_t new_end = old_end;

    if (old_end + grow > t->as->userspace_heap_limit)
        return NULL;

    uint8_t flags = PTE_V | PTE_U | PTE_R | PTE_W;
    if (as_map_range(t->as, pages, old_end, flags) != EOK)
        return NULL;
    last_header->size += grow;
    t->as->userspace_heap_end = new_end;
    return kmalloc_firstfit(&t->as->userspace_heap_blocks, size);
}

/** Free memory previously allocated by malloc.
 *
 * The behavior when ptr is NULL is not defined and none of the provided
 * tests will ever call free with NULL as the parameter. Note that accepting
 * NULL as a parameter follows the C standard behavior, i.e. everything that
 * malloc can return can be passed to free.
 * @param ptr Pointer to memory to be freed.
 */

void as_free(void* ptr) {
    thread_t* t = thread_get_current();
    if (!t || !t->as)
        return;
    heap_header_t* header = (heap_header_t*)((uintptr_t)ptr - sizeof(heap_header_t));
    if (header->magic != MAGIC)
        return;

    header->is_free = true;
    coalesce_free_blocks(header, t->as);
}