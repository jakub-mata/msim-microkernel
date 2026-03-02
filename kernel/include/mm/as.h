// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#ifndef _MM_AS_H
#define _MM_AS_H

#include <adt/list.h>
#include <errno.h>
#include <lib/print.h>
#include <mm/frame.h>
#include <proc/process.h>
#include <proc/thread.h>
#include <types.h>

/*
 * Setup amount of ASIDS that are actually supported by the hardware.
 *
 * We use a a simplification here: MSIM supports full 9 bits of ASIDs and
 * do not require our kernel to detect that.
 *
 * To speed up some of the tests we set this constant from tester.py so that
 * the implementation uses less values and thus more quickly recycles the
 * ASID numbers.
 */
#ifndef HARDWARE_ASIDS_MAX
#define HARDWARE_ASIDS_MAX 512
#endif

#define PAGE_SIZE 4096

#define PAGE_NULL_COUNT 2

#define PTE_COUNT (PAGE_SIZE / sizeof(uint32_t))
#define get_l1_idx_of(vma_start) ((vma_start) / (PAGE_SIZE * PTE_COUNT))
#define KERNEL_VMA_START 0x80000000
#define KERNEL_L1_INDEX get_l1_idx_of(KERNEL_VMA_START)
#define PRINTER_VMA_START 0x90000000
#define PRINTER_L1_INDEX get_l1_idx_of(PRINTER_VMA_START)
#define LOADER_VMA_START 0xF0000000
#define LOADER_L1_INDEX get_l1_idx_of(LOADER_VMA_START)
#define APP_BINARY_L1_INDEX get_l1_idx_of(PROCESS_IMAGE_START)
#define APP_BINARY_L1_MAX_INDEX get_l1_idx_of(PROCESS_IMAGE_START + PROCESS_IMAGE_SIZE)
#define PTE_V 0x01 // Valid
#define PTE_R 0x02 // Read
#define PTE_W 0x04 // Write
#define PTE_X 0x08 // Exec
#define PTE_U 0x10 // User
#define MODE 0x80000000 // satp mode
#define ASID 0x7FC00000 // satp asid
#define PPN 0x003FFFFF // satp ppn  w
#define VPN1 0xFFC00000 // vpn[1]
#define VPN0 0x003FF000 // vpn[0]
#define OFFSET 0x00000FFF // page offset

typedef struct as {
    unative_t satp;
    size_t size;
    size_t thread_owner_count;

    // new in m07
    uintptr_t userspace_heap_start;
    uintptr_t userspace_heap_end;
    uintptr_t userspace_heap_limit;
    list_t userspace_heap_blocks;

} as_t;

errno_t as_try_unmap(as_t* as, uintptr_t va);
errno_t as_map_range(as_t* as, size_t pages_to_alloc, uintptr_t starting_addr, uint8_t flags);
void as_init(void);
as_t* as_create(size_t size, unsigned int flags);
size_t as_get_size(as_t* as);
void as_destroy(as_t* as);
uintptr_t as_get_root_page_table(as_t* as);
errno_t as_try_map(as_t* as, uintptr_t addr_virt, uint8_t flags);

/** Ensure the address space has a valid ASID before context switch.
 *
 * If the ASID was stolen, this will allocate a new one.
 *
 * @param as Address space to prepare.
 * @param needs_shootdown Output: true if TLB shootdown is needed.
 * @return EOK on success, error code otherwise.
 */
errno_t as_prepare_for_switch(as_t* as, bool* needs_shootdown);

#endif
