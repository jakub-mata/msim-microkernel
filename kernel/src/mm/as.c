// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <drivers/disk.h>
#include <drivers/sv32.h>
#include <errno.h>
#include <lib/print.h>
#include <lib/string.h>
#include <mm/as.h>
#include <mm/asid.h>
#include <mm/frame.h>
#include <mm/heap.h>
#include <proc/thread.h>
#include <types.h>

#define UNALLOCATED_PAGE 0

// #include "as-helper.c"
// #include "mm/as-helper.h"

static void memclear(void* mem_p, size_t length) {
    uint8_t* curr = (uint8_t*)mem_p;
    for (size_t i = 0; i < length; ++i) {
        *curr = 0;
        curr++;
    }
}

typedef struct page_entry {
    uint32_t ppn;
    uint8_t flags;
} page_entry_t;

typedef struct virt_addr {
    int vpn1;
    int vpn0;
    int offset;
} virt_addr_t;

static void root_page_table_init(uintptr_t page_phys, uintptr_t first_l0_page_table, size_t size);
static void setup_null_mapping(uintptr_t l1_table_phys, uintptr_t l0_table_phys, size_t l1_index);
static inline void create_blank_entry(uintptr_t table_phys, size_t idx);
static void setup_userspace_mapping(uintptr_t l1_table_phys, size_t l1_index);
static void setup_kernel_mapping(uintptr_t l1_table_phys, size_t l1_index);
static inline void write_pte(uintptr_t table_phys, size_t index, page_entry_t pte);
static inline unative_t satp_create(int asid, uintptr_t root_page_table_phys);
static inline virt_addr_t parse_virt_addr(uint32_t virt_addr);
static inline bool is_nullpage(uintptr_t virt);
static void page_table_walk_reclamation(as_t* as);

static inline void create_blank_entry(uintptr_t table_phys, size_t idx) {
    write_pte(table_phys, idx, (page_entry_t) { .ppn = 0, .flags = 0 });
}

static inline void create_kernel_only_entry(uintptr_t table_phys, size_t idx) {
    write_pte(table_phys, idx, (page_entry_t) { .ppn = (idx * PAGE_SIZE * PTE_COUNT) >> 12, .flags = PTE_V | PTE_R | PTE_W | PTE_X });
}

/**
 * Initializes the root page table for a new address space.
 *
 * This function sets up the L1 (root) page table.
 *
 * @param page_phys The physical address of the allocated L1 page table.
 */
static void root_page_table_init(uintptr_t page_phys, uintptr_t first_l0_page_table, size_t size) {
    size_t userspace_end_idx_l1 = size / (PAGE_SIZE * PTE_COUNT);
    for (size_t idx = 0; idx < PTE_COUNT; ++idx) {
        if (idx == 0) { // Assuming PAGE_NULL_COUNT <= PAGE_ENTRY_COUNT
            setup_null_mapping(page_phys, first_l0_page_table, idx);
        } else if (idx < userspace_end_idx_l1) {
            setup_userspace_mapping(page_phys, idx);
        } else if (idx >= KERNEL_L1_INDEX && idx < KERNEL_L1_INDEX + 4) {
            setup_kernel_mapping(page_phys, idx);
        } else if (
                idx == PRINTER_L1_INDEX
                || idx == LOADER_L1_INDEX
                || idx == APP_BINARY_L1_INDEX
                || idx == get_l1_idx_of(DISK_ADDRESS)) {
            create_kernel_only_entry(page_phys, idx);
            if (idx == LOADER_L1_INDEX)
                break;
        } else {
            create_blank_entry(page_phys, idx);
        }
    }
}

/**
 * Creates an identity mapping for the kernel in each VMA.
 * Creates a megapage for the mapping.
 */
static void setup_kernel_mapping(uintptr_t l1_table_phys, size_t l1_idx) {
    uint32_t pa = l1_idx * PAGE_SIZE * PTE_COUNT;
    write_pte(l1_table_phys, l1_idx, (page_entry_t) { .ppn = pa >> 12, .flags = PTE_V | PTE_R | PTE_W | PTE_X });
}

static void setup_null_mapping(uintptr_t l1_table_phys, uintptr_t l0_table_phys, size_t l1_index) {
    // Link L0 table to L1 table
    write_pte(l1_table_phys, 0, (page_entry_t) { .ppn = l0_table_phys >> 12, .flags = PTE_V });
    /* Zero-out the L0 table. This effectively creates
       null pages as well. */
    for (size_t i = 0; i < PTE_COUNT; i++) {
        create_blank_entry(l0_table_phys, i);
    }
}

static void setup_userspace_mapping(uintptr_t l1_table_phys, size_t l1_index) {
    // Leave the first two 4kB pages nulled
    panic_if(l1_index == 0, "The first page table entry is handled by nullpage, not userspace");
    // On-demand paging
    // set up U-bit
    // write_pte(l1_table_phys, l1_index, (page_entry_t) { .ppn = 0, .flags = 0 });
    create_blank_entry(l1_table_phys, l1_index);
}

static inline void write_pte(uintptr_t table_phys, size_t idx, page_entry_t pte) {
    uint32_t entry = (pte.ppn << 10) | pte.flags;
    volatile uint32_t* table_entry = &((uint32_t*)table_phys)[idx];
    (*(volatile uint32_t*)table_entry) = entry;
}

static inline unative_t satp_create(int asid, uintptr_t root_page_table_phys) {
    panic_if(asid >= HARDWARE_ASIDS_MAX, "overflow on allowed asid: %d", asid);
    panic_if((root_page_table_phys % PAGE_SIZE) != 0, "root page table not aligned");

    unative_t ppn = (root_page_table_phys / PAGE_SIZE) & PPN;
    return MODE | ((unative_t)asid << 22) | ppn;
}

inline virt_addr_t parse_virt_addr(uint32_t virt_addr) {
    return (virt_addr_t) {
        .vpn1 = (virt_addr & VPN1) >> 22,
        .vpn0 = (virt_addr & VPN0) >> 12,
        .offset = (virt_addr & OFFSET)
    };
}

inline bool is_nullpage(uintptr_t virt) {
    return virt < PAGE_SIZE * PAGE_NULL_COUNT;
}

inline void reclaim_frame(uint32_t entry) {
    uintptr_t frame_address = (entry >> 10) << 12;
    frame_free(1, frame_address);
}

static inline bool has_allocated_page(uint32_t entry) {
    return (entry & PTE_V) && ((entry & PTE_R) || (entry & PTE_X));
}

static inline bool points_next(uint32_t page_entry) {
    return (page_entry & PTE_V) && !((page_entry & PTE_R) || (page_entry & PTE_W) || (page_entry & PTE_X));
}

static void page_table_walk_reclamation(as_t* as) {
    size_t l1_entries = (as->size + (PAGE_SIZE * PTE_COUNT) - 1) / (PAGE_SIZE * PTE_COUNT);
    if (l1_entries == 0)
        l1_entries = 1;

    uint32_t* l1_table = (uint32_t*)as_get_root_page_table(as);

    for (size_t idx = 0; idx < l1_entries; ++idx) {
        uint32_t l1_entry = l1_table[idx];

        if (points_next(l1_entry)) {
            uintptr_t l0_phys = (l1_entry >> 10) << 12;
            uint32_t* l0_table = (uint32_t*)l0_phys;

            for (size_t j = 0; j < PTE_COUNT; ++j) {
                if (has_allocated_page(l0_table[j]))
                    reclaim_frame(l0_table[j]);
            }
            reclaim_frame(l1_entry);
        }
    }

    frame_free(1, as_get_root_page_table(as));
}

errno_t as_map_range(as_t* as, size_t pages_to_alloc, uintptr_t starting_addr, uint8_t flags) {
    uintptr_t ending_addr = starting_addr;
    for (size_t i = 0; i < pages_to_alloc; i++) {
        errno_t err = as_try_map(as, ending_addr, flags);
        if (err != EOK) {
            uintptr_t rollback = starting_addr;
            while (rollback < ending_addr) {
                as_try_unmap(as, rollback);
                rollback += PAGE_SIZE;
            }
            return err;
        }
        ending_addr += PAGE_SIZE;
    }
    return EOK;
}

static inline bool l0_empty(uint32_t* l0_table) {
    for (size_t i = 0; i < PTE_COUNT; i++) {
        if (has_allocated_page(l0_table[i]))
            return false;
    }
    return true;
}

errno_t as_try_unmap(as_t* as, uintptr_t va) {
    virt_addr_t v = parse_virt_addr(va);
    uint32_t* l1_table = (uint32_t*)as_get_root_page_table(as);

    uint32_t l1_entry = l1_table[v.vpn1];
    if (points_next(l1_entry)) {
        uintptr_t l0_phys = (l1_entry >> 10) << 12;
        uint32_t* l0_table = (uint32_t*)l0_phys;

        if (has_allocated_page(l0_table[v.vpn0])) {
            reclaim_frame(l0_table[v.vpn0]);
            l0_table[v.vpn0] = 0;
        }
        if (l0_empty(l0_table)) {
            reclaim_frame(l1_entry);
            l1_table[v.vpn1] = 0;
        }
    }
    return EOK;
}

/** Initializes support for address spaces.
 *
 * Called once at system boot.
 */
void as_init(void) {
    asid_init(HARDWARE_ASIDS_MAX);
}

/** Create new address space of given size.
 *
 * The address space must start at address (PAGE_SIZE * PAGE_NULL_COUNT).
 *
 * @param size Address space size (in bytes), aligned to PAGE_SIZE.
 * @param flags Flags (unused).
 * @return New address space.
 * @retval NULL Out of memory.
 */
as_t* as_create(size_t size, unsigned int flags) {
    uintptr_t root_phys;
    uintptr_t first_l0_page_table;
    // The first page -> root page table
    // Others -> VMA
    if (frame_alloc(1, &root_phys) != EOK) // ENOMEM
        return NULL;
    if (frame_alloc(1, &first_l0_page_table) != EOK) {
        frame_free(1, root_phys);
        return NULL;
    }

    memclear((void*)root_phys, PAGE_SIZE);
    root_page_table_init(root_phys, first_l0_page_table, size);

    as_t* as = (as_t*)kmalloc(sizeof(as_t));
    if (as == NULL) {
        frame_free(1, root_phys);
        frame_free(1, first_l0_page_table);
        return NULL;
    }
    // create_usespace
    as->satp = satp_create(0, root_phys);
    // satp stores ...
    as->size = size;
    as->thread_owner_count = 1;

    int asid = asid_get(as);
    if (asid < 0) {
        frame_free(1, root_phys);
        frame_free(1, first_l0_page_table);
        kfree(as);
        return NULL;
    }
    as->satp = satp_create(asid, root_phys);

    return as;
}

/** Get the size (in bytes) of a given address space. */
size_t as_get_size(as_t* as) {
    return as->size; // Including null pages
}

/* Tells whether a frame is allocated for a given PTE */
static inline bool is_frame_alloc(uint32_t page_entry) {
    return page_entry & PTE_V;
}

/** Destroy a given address space, freeing all the memory.
 *
 * It is not expected that a user will call this function directly: an address
 * space should be destroyed when its last thread exits. Therefore one should
 * keep track of owning threads (such API is not defined by the tests and is
 * implementation specific) and when the counter reaches zero, call this
 * function.
 *
 * Note that this function is called explicitly only in unit tests for
 * the as_t structure.
 */
void as_destroy(as_t* as) {
    int asid = (as->satp >> 22) & 0x1FF;
    asid_reclaim(asid);
    // Walk through the page table and reclaim frames
    page_table_walk_reclamation(as);
    kfree(as);
    as = NULL;
}

errno_t as_prepare_for_switch(as_t* as, bool* needs_shootdown) {
    return asid_ensure_valid(as, needs_shootdown);
}

/** Get physical address of root page table.
 *
 * The function should return complete physical address, i.e. not only PPN.
 *
 * satp layout:
 * | Mode | ASID | PPN |
 *   (1)    (9)    (22)
 *
 * @param as Address space to use.
 * @return Physical address of root page table.
 */
uintptr_t as_get_root_page_table(as_t* as) {
    uint32_t satp_ppn = as->satp & PPN;
    return satp_ppn * PAGE_SIZE;
}

static inline uint32_t alloc_and_map_page(uintptr_t page_table_phys, int idx, uint8_t flags) {
    uint32_t pte = ((uint32_t*)page_table_phys)[idx];
    uintptr_t alloc_page_phys;
    if (!is_frame_alloc(pte)) {
        // Allocate page
        errno_t err = frame_alloc(1, &alloc_page_phys);
        if (err != EOK)
            return UNALLOCATED_PAGE;
        // Map alloc_page to page table
        memclear((void*)alloc_page_phys, PAGE_SIZE);
    } else
        alloc_page_phys = (pte >> 10) << 12;

    write_pte(page_table_phys, idx, (page_entry_t) { .ppn = alloc_page_phys >> 12, .flags = flags });
    return alloc_page_phys;
}

static inline bool is_user_address(as_t* as, uintptr_t va) {
    // nepatri null pages taky do size ?
    return va >= PAGE_NULL_COUNT * PAGE_SIZE && va < PAGE_NULL_COUNT * PAGE_SIZE + as->size;
}

/** Try to create a mapping for a virtual address.
 *
 * If such address is accessing, a mapping is created
 * in a respective page table(s).
 *
 * @returns EINVAL as is null
 *          EFAULT addr_virt falls to nullpage
 *          ENOMEM failed to allocate a page (altough the
 * user should have access to it)
 */
errno_t as_try_map(as_t* as, uintptr_t addr_virt, uint8_t flags) {
    if (as == NULL)
        return EINVAL;
    dprintk("PRINTNG TESTING MAPPING ADDRESS: size=%x, address=%p.", as->size, addr_virt);
    if (is_nullpage(addr_virt)) {
        dprintk("Accessing nullpage at %p.", (void*)addr_virt);
        return EFAULT;
    }
    if (addr_virt >= as->size + PAGE_NULL_COUNT * PAGE_SIZE) {
        dprintk("Accessing memory out-of-size: size=%x, address=%p.", as->size, addr_virt);
        return EFAULT;
    }
    uintptr_t l1_table_phys = as_get_root_page_table(as);
    virt_addr_t virt_parsed = parse_virt_addr(addr_virt);

    // Handle L1 (root) page table
    uintptr_t l0_page_phys = alloc_and_map_page(l1_table_phys, virt_parsed.vpn1, PTE_V);

    if (l0_page_phys == UNALLOCATED_PAGE)
        return ENOMEM;

    // Handle L0 (leaf) page table
    uintptr_t page_phys = alloc_and_map_page(l0_page_phys, virt_parsed.vpn0, flags);
    if (page_phys == UNALLOCATED_PAGE)
        return ENOMEM;
    return EOK;
}
