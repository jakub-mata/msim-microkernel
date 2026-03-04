// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <ktest.h>
#include <ktest/disk.h>

/*
 * Basic disk writing test. Go over sectors, fill them with
 * specific pattern and then check that the pattern is there.
 */

static uint8_t temp_buf[2 * DISK_SECTOR_SIZE];

void kernel_test(void) {
    ktest_start("disk/write");

    disk_t* disk = disk_get_current();

    uint64_t disk_size = disk_get_size(disk);
    ktest_assert(disk_size > 0, "This test requires non-zero disk size");

    uint64_t sector_count = disk_size / DISK_SECTOR_SIZE;

    for (size_t sector = 1; sector < sector_count; sector *= 2) {
        ktest_write_and_read_back_sector(disk, sector, temp_buf);
    }

    ktest_passed();
}
