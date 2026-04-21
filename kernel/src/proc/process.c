// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <adt/align.h>
#include <adt/list.h>
#include <drivers/csr.h>
#include <errno.h>
#include <exc.h>
#include <fs/minix.h>
#include <lib/string.h>
#include <mm/as.h>
#include <mm/frame.h>
#include <mm/heap.h>
#include <mm/self.h>
#include <proc/process.h>
#include <proc/scheduler.h>
#include <proc/thread.h>
#include <proc/userspace.h>
#include <types.h>

static list_t process_list;
static pid_t pid_counter;

void process_init(void) {
    list_init(&process_list);
    pid_counter = 0;
}

void as_heap_init(as_t* as, size_t size) {
    // just init heap list and wait for malloc to resize heap dynamically
    if (USER_HEAP_START >= (uintptr_t)size) {
        dprintk("NO MEMORY FOR HEAP");
        return;
    }
    as->userspace_heap_start = uintptr_align_up(USER_HEAP_START, PAGE_SIZE);
    as->userspace_heap_end = uintptr_align_up(USER_HEAP_START, PAGE_SIZE);
    as->userspace_heap_limit = (uintptr_t)size;
    list_init(&as->userspace_heap_blocks);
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

#ifndef KERNEL_HEAP_ALLOCATOR_MINIMAL_IMPLEMENTATION
void* as_malloc(size_t size) {
    thread_t* t = thread_get_current();
    if (!t || !t->as || size == 0)
        return NULL;

    size = size_align_up(size, ALIGNMENT);
    void* ptr = kmalloc_firstfit(&t->as->userspace_heap_blocks, size);
    if (ptr)
        return ptr;

    size_t needed;
    heap_header_t* last = NULL;

    if (list_is_empty(&t->as->userspace_heap_blocks)) {
        needed = size + sizeof(heap_header_t);
    } else {
        link_t* tail = list_tail(&t->as->userspace_heap_blocks);
        last = list_item(tail, heap_header_t, link);
        needed = size + sizeof(heap_header_t) - last->size;
    }

    size_t grow = size_align_up(needed, PAGE_SIZE);
    size_t pages = grow / PAGE_SIZE;

    uintptr_t old_end = t->as->userspace_heap_end;
    uintptr_t new_end = old_end + grow;

    if (new_end > t->as->userspace_heap_limit)
        return NULL;

    uint8_t flags = PTE_V | PTE_U | PTE_R | PTE_W;
    if (as_map_range(t->as, pages, old_end, flags) != EOK)
        return NULL;

    if (list_is_empty(&t->as->userspace_heap_blocks)) {
        setup_first_header(&t->as->userspace_heap_blocks, old_end, new_end);
    } else {
        last->size += grow;
    }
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
    if (!t || !t->as || ptr == NULL)
        return;
    heap_header_t* header = (heap_header_t*)((uintptr_t)ptr - sizeof(heap_header_t));
    if (header->magic != MAGIC)
        return;

    header->is_free = true;
    coalesce_free_blocks(header);
}
#endif // KERNEL_HEAP_ALLOCATOR_MINIMAL_IMPLEMENTATION

static void copy_memory(uintptr_t destination, uintptr_t source, size_t n) {
    bool sip = interrupts_disable();
    uint8_t* dest = (uint8_t*)destination;
    const uint8_t* src = (const uint8_t*)source;

    if (dest < src) {
        for (size_t i = 0; i < n; i++) {
            dest[i] = src[i];
        }
    } else if (dest > src) {
        for (size_t i = n; i > 0; i--) {
            dest[i - 1] = src[i - 1];
        }
    }
    interrupts_restore(sip);
}
/*
static void* entry(void* data) {
    copy_memory(0x4000, PROCESS_IMAGE_START + 0x4000, PROCESS_IMAGE_SIZE - 0x4000);
    cpu_jump_to_userspace(USER_STACK_START + USER_STACK_PAGES * PAGE_SIZE, (uintptr_t)PROCESS_ENTRY_POINT);
    return NULL;
}
*/
static void* entry(void* data) {
    process_t* proc = (process_t*)data;
    dprintk("Process size: %x; Image start: %x; Binary size: %x\n", proc->total_vm_size, proc->image_start, proc->binary_size);
    // The actual code starts at 0x4000 offset in the binary.
    // The total size of the binary (including padding) is proc->binary_size.
    // So, the size of the actual code part is proc->binary_size - 0x4000.
    // Ensure we don't copy negative size if binary_size is less than 0x4000 (shouldn't happen for valid apps)
    // size_t code_size = (proc->binary_size > 0x4000) ? (proc->binary_size - 0x4000) : 0;
    copy_memory(0x4000, (proc->image_start + 0x4000), proc->binary_size - 0x4000);
    cpu_jump_to_userspace(USER_STACK_START + USER_STACK_PAGES * PAGE_SIZE, (uintptr_t)PROCESS_ENTRY_POINT);
    return NULL;
}

static inline uintptr_t satp_root_phys(unative_t satp) {
    return (satp & PPN) << 12;
}

static inline uintptr_t pte_root_phys(unative_t pte) {
    return ((pte >> 10) & PPN) << 12;
}

static void userspace_map_stack(as_t* as) {
    uint8_t flags = PTE_V | PTE_U | PTE_R | PTE_W;
    errno_t err = as_map_range(as, USER_STACK_PAGES, USER_STACK_START, flags);
    panic_if(err != EOK, "Failed to map stack pages");
}

static void userspace_map_image(as_t* as) {
    size_t max_pages = (PROCESS_IMAGE_SIZE + PAGE_SIZE - 1) / PAGE_SIZE;
    uint8_t flags = PTE_V | PTE_U | PTE_R | PTE_X | PTE_W;
    errno_t err = as_map_range(as, max_pages, 0x4000, flags);
    panic_if(err != EOK, "Failed to map image pages");
}

static void userspace_map_heap(as_t* as, size_t process_memory_size) {
    as_heap_init(as, process_memory_size);
}

static void map_userspace(as_t* as, size_t process_memory_size) {
    // assert() process_memory_size > PROCESS_MEMORY_SIZE
    // null maping 0x1000-0x2000
    userspace_map_stack(as);
    userspace_map_image(as);
    userspace_map_heap(as, process_memory_size);
}

/** Create new userspace process.
 *
 * @param process_out Where to place the initialized process_t structure.
 * @param image_location Virtual address (in kernel segment) where is the image of the raw application binary.
 * @param image_size Size of the application binary image.
 * @param process_memory_size Amount of virtual memory to give to the application (at least image_size).
 * @return Error code.
 * @retval EOK Process was created and its main thread started.
 * @retval ENOMEM Not enough memory to complete the operation.
 * @retval EINVAL Invalid call (unaligned size etc.).
 * 0x00000000 - null (if stack overflow)
 * 0x00001000 - null (if stack overflow)
 * 0x00002000 - stack
 * 0x00003000 - stack
 * 0x00004000 - function binary
 * followed by heap ...
 */
errno_t process_create(process_t** process_out, uintptr_t image_location, size_t image_size, size_t process_memory_size) {
    bool sip = interrupts_disable();
    thread_t* thread = NULL;
    process_t* proc = NULL;
    errno_t err;

    proc = kmalloc(sizeof(process_t));
    if (proc == NULL) {
        interrupts_restore(sip);
        return ENOMEM;
    }
    proc->binary_size = image_size; // Store the actual binary size
    proc->total_vm_size = process_memory_size; // Store the total virtual memory size
    proc->image_start = image_location;
    proc->pid = pid_counter++;
    link_init(&proc->process_l);
    list_append(&process_list, &proc->process_l);

    err = thread_create_new_as(&thread, entry, proc, 1, "Creating new process", process_memory_size);
    if (err != EOK) {
        kfree(proc);
        interrupts_restore(sip);
        return err;
    }

    map_userspace(thread->as, process_memory_size);
    proc->user_thread = thread;
    *process_out = proc;

    interrupts_restore(sip);

    return EOK;
}

inline static bool app_loaded_by_sim(uintptr_t image_start) {
    return image_start == PROCESS_IMAGE_START;
}

/** Wait for termination of another process.
 *
 * @param process Process to wait for.
 * @param exit_status Where to place the process exit status (return value from main).
 * @return Error code.
 * @retval EOK Joined successfully.
 * @retval EBUSY Some other thread is already joining this process.
 * @retval EKILLED Process was killed.
 * @retval EINVAL Invalid process.
 */
errno_t process_join(process_t* process, int* exit_status) {
    bool sip = interrupts_disable();

    if (process == NULL) {
        interrupts_restore(sip);
        return EINVAL;
    }

    if (process->user_thread->state == THREAD_STATE_KILLED) {
        interrupts_restore(sip);
        return EKILLED;
    }

    void* return_value = NULL;
    errno_t err = thread_join(process->user_thread, &return_value);
    if (err != EOK) {
        interrupts_restore(sip);
        return err;
    } 
    *exit_status = (int)(uintptr_t)return_value;
    list_remove(&process->process_l);
    if (process->image_start != 0 && !app_loaded_by_sim(process->image_start)) {
        kfree((void*)(process->image_start));
    }
    kfree(process);

    interrupts_restore(sip);
    return err;
}

static errno_t load_from_disk(uint16_t ino, void** image_buffer_out, size_t* size_out) {
    minixfs_t* fs = minixfs_get_current();
    if (fs == NULL) {
        return ENOENT;
    }
    minix_inode_t image_inode;
    errno_t err = minixfs_read_inode(fs, ino, &image_inode);
    if (err != EOK) {
        return err;
    }
    void* image_buffer = kmalloc(image_inode.i_size);
    if (image_buffer == NULL) {
        return ENOMEM;
    }
    size_t bytes_read = 0;
    err = minixfs_read_file(fs, &image_inode, image_buffer, 0, image_inode.i_size, &bytes_read);
    if (err != EOK || bytes_read != image_inode.i_size) {
        kfree(image_buffer);
        return err;
    }
    *image_buffer_out = image_buffer;
    *size_out = image_inode.i_size;
    return EOK;
}

/** Spawn a new userspace process from a file on disk.
 *
 * @param process Where to place the initialized process_t structure.
 * @param ino Inode number of the executable file.
 * @return Error code.
 * @retval EOK Process was spawned successfully.
 * @retval ENOENT File not found, is not executable or not a regular file.
 * @retval ENOMEM Not enough memory.
 * @retval EBUSY Filesystem I/O error.
 */
errno_t process_spawn(process_t** process, uint16_t ino) {
    panic_if(process == NULL, "passed process pointer is NULL");
    bool sip = interrupts_disable();

    void* image_buffer = NULL;
    size_t image_size = 0;
    errno_t err = load_from_disk(ino, &image_buffer, &image_size);
    if (err != EOK || image_buffer == NULL) {
        interrupts_restore(sip);
        return err;
    }

    err = process_create(process, (uintptr_t)image_buffer, image_size, PROCESS_MEMORY_SIZE);
    if (err != EOK) {
        kfree(image_buffer);
        interrupts_restore(sip);
        return err;
    }
    interrupts_restore(sip);
    return EOK;
}

/** Get a process by its PID.
 *
 * @param pid Process ID to look up.
 * @return Process pointer, or NULL if not found.
 */
process_t* process_get_by_pid(pid_t pid) {
    list_foreach(process_list, process_t, process_l, proc) {
        if (proc->pid == pid)
            return proc;
    }
    return NULL;
}
