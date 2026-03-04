// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <ktest.h>
#include <ktest/heap.h>

/*
 * Test whether the `disk_size` function returns correct size.
 */

#define KTEST_EXPECTED_DISK_SIZE 0x1000000 // 16 MB, set in msim.conf

void kernel_test(void) {
    ktest_start("disk/size");

    disk_t* disk = disk_get_current();

    uint64_t disk_size = disk_get_size(disk);

    dprintk("Got size 0x%x.", disk_size);

    ktest_assert(disk_size == KTEST_EXPECTED_DISK_SIZE,
            "Disk size is incorrect. Expected 0x%x bytes, got 0x%x.",
            KTEST_EXPECTED_DISK_SIZE,
            disk_size);

    ktest_passed();
}
