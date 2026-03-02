// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <adt/bitmap.h>
#include <adt/bits.h>
#include <debug.h>
#include <exc.h>
#include <lib/print.h>
#include <mm/frame.h>
#include <mm/self.h>
#include <types.h>

static bitmap_t frame_bitmap;
static bitmap_unit_t* frame_bitmap_storage = NULL;
static uintptr_t frame_start;
static size_t frame_count;

/**
 * Check whether memory exists at given virtual address.
 *
 * @param virt_addr Virtual address to check.
 * @return Bool indicating whether memory exists.
 */
static inline bool mem_exists(uintptr_t virt_addr) {
    volatile uint32_t* ptr = (volatile uint32_t*)virt_addr;
    uint32_t old = *ptr;
    *ptr = 0xDEADBEEF;
    bool exists = (*ptr == 0xDEADBEEF);
    *ptr = old;
    return exists;
}

/**
 * Initializes frame allocator.
 *
 * Called once at system boot.
 */
void frame_init(void) {
    uintptr_t kernel_end = kernel_get_image_end();
    uintptr_t virt_start = uintptr_align_up(kernel_end, FRAME_SIZE);
    uintptr_t virt_limit = virt_start + FRAME_KSEG0_SIZE;

    uintptr_t low = virt_start;
    uintptr_t high = virt_limit;
    uintptr_t virt_end = virt_start;

    while (low < high) {
        uintptr_t mid = low + ((high - low) / 2);
        mid = uintptr_align_down(mid, FRAME_SIZE);

        if (mem_exists(mid)) {
            virt_end = mid + FRAME_SIZE;
            low = mid + FRAME_SIZE;
        } else {
            high = mid;
        }
    }

    frame_start = virt_start;
    frame_count = (virt_end - virt_start) / FRAME_SIZE;
    assert(frame_count > 0 && "Not enough memory for at least 1 frame");

    size_t bitmap_size = BITMAP_GET_STORAGE_SIZE(frame_count);
    size_t bitmap_frames = (bitmap_size + FRAME_SIZE - 1) / FRAME_SIZE;

    frame_bitmap_storage = (bitmap_unit_t*)virt_start;

    bitmap_init(&frame_bitmap, frame_count, frame_bitmap_storage);
    bitmap_clear_range(&frame_bitmap, 0, frame_count);

    bitmap_fill_range(&frame_bitmap, 0, bitmap_frames);
    dprintk("We have %d frames available.\n", frame_count);
}

/**
 * Allocate continuous sequence of physical frames.
 *
 * The allocated frames can be returned by frame_free.
 *
 * Note that frame_free must be given the number of frames being freed.
 * This means that the frame allocator does not need to record the number
 * of frames allocated (only their allocation state: allocated or free).
 *
 * The provided tests will always call this function with count being a power
 * of two (and at least 1). But the implementation may choose to not restrict
 * the caller with this requirement. The restriction is meant to allow
 * implementing a class of frame allocators which require it.
 *
 * @param count How many frames to allocate.
 * @param phys Output-value pointer to the physical address of the
 * first frame in sequence.
 * @return Error code.
 * @retval EOK Frames allocated.
 * @retval ENOMEM Not enough memory.
 */
errno_t frame_alloc(size_t count, uintptr_t* phys) {
    assert(count > 0);
    // Feel free to remove this assertion if your allocator does not require
    // it (see the reasoning in the documentation comment above).
    // assert(is_power_of_two(count));

    bool saved = interrupts_disable();

    size_t index;
    errno_t err = bitmap_find_range(&frame_bitmap, count, false, &index);
    if (err != EOK) {
        interrupts_restore(saved);
        return ENOMEM;
    }

    if (index + count > frame_count) {
        interrupts_restore(saved);
        return ENOMEM;
    }

    bitmap_fill_range(&frame_bitmap, index, count);
    uintptr_t addr = frame_start + (index * FRAME_SIZE);
    *phys = addr;
    interrupts_restore(saved);
    return EOK;
}

/**
 * Free continuous sequence of physical frames.
 *
 * The returned frames were previously allocated by frame_alloc.
 *
 * @param count How many frames to free.
 * @param phys Physical address of the first frame in sequence.
 * @return Error code.
 * @retval EOK Frames freed.
 * @retval ENOENT Invalid frame address.
 * @retval EBUSY Some frames were not allocated (double free).
 */
errno_t frame_free(size_t count, uintptr_t phys) {
    assert(count > 0);

    if (phys < frame_start) {
        return ENOENT;
    }

    uintptr_t offset = phys - frame_start;
    if (offset % FRAME_SIZE != 0) {
        return ENOENT;
    }

    size_t index = offset / FRAME_SIZE;
    if (index + count > frame_count) {
        return ENOENT;
    }

    bool saved = interrupts_disable();

    if (!bitmap_check_range_is(&frame_bitmap, index, count, true)) {
        interrupts_restore(saved);
        return EBUSY;
    }

    bitmap_clear_range(&frame_bitmap, index, count);
    interrupts_restore(saved);
    return EOK;
}

size_t frame_available_count() {
    return frame_count;
}