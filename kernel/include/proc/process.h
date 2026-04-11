// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#ifndef _PROC_PROCESS_H
#define _PROC_PROCESS_H

#include <errno.h>
#include <mm/as.h>
#include <proc/thread.h>
#include <types.h>

/** Virtual address of the entry point to userspace application. */
#define PROCESS_ENTRY_POINT 0x00004000

/** Virtual address where the application binary is mounted in MSIM. */
#define PROCESS_IMAGE_START 0xB8000000

/** Maximum size of the application binary.
 *
 * This specifies the safe upper bound of the application binary size. If you
 * need to map the application binary to a specific address (e.g., different
 * from hard-wired identity mapping), you can safely map this amount of
 * memory.
 *
 * The PROCESS_IMAGE_SIZE specifies the actual image size to copy.
 */
#define PROCESS_IMAGE_MAX_SIZE (1024 * 1024 * 4)

/** Actual size of the application binary. */
#define PROCESS_IMAGE_SIZE (1024 * 128)

#ifndef PROCESS_MEMORY_SIZE
/** Amount of virtual memory to give to the userspace process. */
#define PROCESS_MEMORY_SIZE (PROCESS_IMAGE_SIZE * 2)
#endif

#if PROCESS_MEMORY_SIZE < PROCESS_IMAGE_SIZE
#error "Cannot give less memory than image size!"
#endif

/** Address where starts stack in userspace*/
#define USER_STACK_START 0x2000
/** Stack page size*/
#define USER_STACK_PAGES 2

/** Binary of application*/
#define USER_APP_START 0x4000

/** Binary of application*/
#define USER_HEAP_START (USER_APP_START + PROCESS_IMAGE_SIZE)
#if USER_APP_START + PROCESS_IMAGE_MAX_SIZE <= PROCESS_MEMORY_SIZE
#error "Userspace layout exceeds PROCESS_MEMORY_SIZE"
#endif

#define USER_MAX_HEAP_SIZE (PROCESS_MEMORY_SIZE - (USER_APP_START + PROCESS_IMAGE_MAX_SIZE))
#define USER_MAX_HEAP_END (USER_HEAP_START + USER_MAX_HEAP_SIZE)
/** Filename of the initial userspace process. */
#define INIT_PROCESS_NAME "init.bin"

/** Process ID type. */
typedef int pid_t;

/** Information about existing process. */
typedef struct {
    thread_t* user_thread;
    uintptr_t image_start;
    size_t binary_size; // Actual size of the binary loaded from disk (including padding)
    size_t total_vm_size; // Total virtual memory size allocated for the process
    
    link_t process_l;
    pid_t pid;
} process_t;

void as_free(void* ptr);
void* as_malloc(size_t size);
void as_heap_init(as_t* as, size_t size);

void process_init(void);
errno_t process_create(process_t** process, uintptr_t image_location, size_t image_size, size_t process_memory_size);
errno_t process_join(process_t* process, int* exit_status);
errno_t process_spawn(process_t** process, uint16_t ino);

process_t* process_get_by_pid(pid_t pid);

#endif
