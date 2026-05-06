// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include "sys-fs-lookup.c"
#include "sys-proc.c"
#include <drivers/csr.h>
#include <drivers/machine.h>
#include <drivers/printer.h>
#include <drivers/sv32.h>
#include <drivers/timer.h>
#include <exc.h>
#include <fs/minix.h>
#include <ipc/mqueue.h>
#include <lib/print.h>
#include <lib/string.h>
#include <mm/as.h>
#include <proc/thread.h>

typedef enum {
    SYSCALL_EXIT,
    SYSCALL_PUTCHAR,
    SYSCALL_MALLOC,
    SYSCALL_FREE,
    SYSCALL_PROC_INFO,
    SYSCALL_FS_LOOKUP,
    SYSCALL_PROC_SPAWN,
    SYSCALL_PROC_WAIT,
    SYSCALL_MQ_CREATE,
    SYSCALL_MQ_SEND,
    SYSCALL_MQ_RECV,
    SYSCALL_MQ_RECV_BLOCK,
    SYSCALL_MQ_DESTROY,
    SYSCALL_LAST
} syscall_t;

typedef struct {
    unative_t id;
    size_t virt_mem_size;
    size_t total_ticks;
} np_proc_info_t;

/** Handles a syscall.
 *
 * The function receives a pointer to an exception context, which
 * represents the snapshot of CPU and (some) CP0 registers at the
 * time of the syscall.
 */
void handle_syscall(exc_context_t* exc_context) {
    // Syscall is stored in a0
    // syscall argumetns are stored in a1-a4
    syscall_t id = (syscall_t)exc_context->a0;
    switch (id) {
    case SYSCALL_PUTCHAR:
        printer_putchar((char)exc_context->a1);
        exc_context->a0 = 0;
        break;

    case SYSCALL_EXIT:
        thread_finish((void*)exc_context->a1);
        break;

#ifndef KERNEL_HEAP_ALLOCATOR_MINIMAL_IMPLEMENTATION
    case SYSCALL_MALLOC: {
        size_t size = (size_t)exc_context->a1;
        void* ptr = as_malloc(size);
        exc_context->a0 = (unative_t)ptr;
        break;
    }
    case SYSCALL_FREE: {
        void* ptr = (void*)exc_context->a1;
        as_free(ptr);
        exc_context->a0 = 0;
        break;
    }
#endif // KERNEL_HEAP_ALLOCATOR_MINIMAL_IMPLEMENTATION
    case SYSCALL_PROC_INFO: {
        thread_t* thread = thread_get_current();
        uintptr_t uaddr = exc_context->a1;

        uintptr_t start = PAGE_NULL_COUNT * PAGE_SIZE;
        uintptr_t end = start + thread->as->size;
        if (uaddr < start || uaddr + sizeof(np_proc_info_t) > end) {
            exc_context->a0 = 1;
            break;
        }

        thread->syscall_failed = false;
        thread->in_syscall = true;

        np_proc_info_t* info = (np_proc_info_t*)uaddr;

        info->id = (unative_t)thread;
        info->virt_mem_size = thread->as->size;
        size_t ticks = (size_t)exc_context->a1;
        info->total_ticks = ++ticks;

        thread->in_syscall = false;

        exc_context->a0 = 0;
        break;
    }
    case SYSCALL_FS_LOOKUP: {
        interrupts_restore(true);
        int ino = sys_fs_lookup((const char*)exc_context->a1);
        interrupts_disable();
        exc_context->a0 = ino;
        break;
    }
    case SYSCALL_PROC_SPAWN: {
        pid_t pid = sys_proc_spawn((uint16_t)exc_context->a1);
        exc_context->a0 = pid;
        break;
    }
    case SYSCALL_PROC_WAIT: {
        int exit_code = sys_proc_wait((pid_t)exc_context->a1);
        exc_context->a0 = exit_code;
        break;
    }
    case SYSCALL_MQ_CREATE: {
        fourcc_t name = (fourcc_t)exc_context->a1;
        size_t max_msgs = (size_t)exc_context->a2;
        size_t msg_size = (size_t)exc_context->a3;
        int exit_code = mq_lookup_or_create(name, max_msgs, msg_size);
        exc_context->a0 = exit_code;
        break;
    }
    case SYSCALL_MQ_SEND: {
        fourcc_t name = (fourcc_t)exc_context->a1;
        const void*  max_msgs = (const void*)exc_context->a2;
        size_t msg_size = (size_t)exc_context->a3;
        int exit_code = mq_send(name, max_msgs, msg_size);
        exc_context->a0 = exit_code;
        break;
    }
    case SYSCALL_MQ_RECV: {
        fourcc_t name = (fourcc_t)exc_context->a1;
        void* max_msgs = (void*)exc_context->a2;
        size_t* msg_size = (size_t*)exc_context->a3;
        int exit_code = mq_recv(name, max_msgs, msg_size);
        exc_context->a0 = exit_code;
        break;
    }
    case SYSCALL_MQ_RECV_BLOCK: {
        fourcc_t name = (fourcc_t)exc_context->a1;
        void* max_msgs = (void*)exc_context->a2;
        size_t* msg_size = (size_t*)exc_context->a3;
        int exit_code = mq_recv_blocking(name, max_msgs, msg_size);
        exc_context->a0 = exit_code;
        break;
    }
    case SYSCALL_MQ_DESTROY: {
        fourcc_t name = (fourcc_t)exc_context->a1;
        int exit_code = mq_destroy(name);
        exc_context->a0 = exit_code;
        break;
    }
    default:
        break;
    }
    exc_context->sepc += 4;
}
