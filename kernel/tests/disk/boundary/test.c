// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <ktest.h>
#include <ktest/disk.h>
#include <mm/heap.h>

/*
 * Test that sector 0 (first) and the very last sector can both be written
 * and read back correctly. These boundary sectors are the most likely
 * to expose off-by-one errors in sector addressing.
 */

static uint8_t temp_buf[2 * DISK_SECTOR_SIZE];

void kernel_test(void) {
    ktest_start("disk/boundary");

    disk_t* disk = disk_get_current();

    uint64_t disk_size = disk_get_size(disk);
    uint64_t sector_count = disk_size / DISK_SECTOR_SIZE;

    uint8_t* buf = kmalloc(DISK_SECTOR_SIZE);
    ktest_assert(buf != NULL, "kmalloc failed");

    ktest_write_and_read_back_sector(disk, 0, temp_buf);
    ktest_write_and_read_back_sector(disk, sector_count - 1, temp_buf);

    kfree(buf);

    ktest_passed();
}
