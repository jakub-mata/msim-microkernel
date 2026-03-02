// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <adt/bitmap.h>
#include <drivers/sv32.h>
#include <mm/as.h>
#include <mm/asid.h>
#include <mm/heap.h>
#include <proc/thread.h>

#define RISCV_MAX_ASID (1 << 9)
#define SATP_ASID_SHIFT 22
#define SATP_ASID_MASK 0x1FF
#define ASID_INVALID (-1)

static bitmap_t asid_pool;
static bitmap_unit_t* asid_pool_storage;
static as_t** asid_owners;
static int max_asid_count;
static int steal_hint;

void asid_init(int max_asid) {
    assert(max_asid > 0 && max_asid <= RISCV_MAX_ASID);
    max_asid_count = max_asid;
    steal_hint = 0;

    asid_pool_storage = (bitmap_unit_t*)kmalloc(max_asid);
    asid_owners = (as_t**)kmalloc(max_asid * sizeof(as_t*));
    panic_if(!asid_pool_storage || !asid_owners, "asid pool alloc failed");

    bitmap_init(&asid_pool, max_asid, asid_pool_storage);
    bitmap_clear_range(&asid_pool, 0, max_asid);
    for (int i = 0; i < max_asid; i++)
        asid_owners[i] = NULL;
}

int asid_get(as_t* requester) {
    size_t asid;
    if (bitmap_find_range(&asid_pool, 1, false, &asid) == EOK) {
        bitmap_fill_range(&asid_pool, asid, 1);
        asid_owners[asid] = requester;
        return (int)asid;
    }

    thread_t* cur = thread_get_current();
    as_t* cur_as = (cur) ? cur->as : NULL;

    for (int j = 0; j < max_asid_count; j++) {
        int i = (steal_hint + j) % max_asid_count;
        as_t* victim = asid_owners[i];
        if (!victim || victim == cur_as)
            continue;
        asid_owners[i] = requester;
        steal_hint = (i + 1) % max_asid_count;
        return i;
    }
    return ASID_INVALID;
}

void asid_reclaim(int asid) {
    if (asid >= 0 && asid < max_asid_count) {
        asid_owners[asid] = NULL;
        bitmap_clear_range(&asid_pool, asid, 1);
    }
}

int asid_ensure_valid(as_t* as, bool* needs_shootdown) {
    if (!as)
        return EINVAL;
    int cur_asid = (as->satp >> SATP_ASID_SHIFT) & SATP_ASID_MASK;
    if (cur_asid >= 0 && cur_asid < max_asid_count && asid_owners[cur_asid] == as) {
        if (needs_shootdown)
            *needs_shootdown = false;
        return EOK;
    }

    int new_asid = asid_get(as);
    if (new_asid == ASID_INVALID)
        return ENOMEM;
    as->satp = (as->satp & ~((unative_t)SATP_ASID_MASK << SATP_ASID_SHIFT)) | ((unative_t)new_asid << SATP_ASID_SHIFT);
    if (needs_shootdown)
        *needs_shootdown = true;
    return EOK;
}
