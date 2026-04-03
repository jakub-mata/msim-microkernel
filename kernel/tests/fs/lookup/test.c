// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <fs/minix.h>
#include <ktest.h>
#include <ktest/minix.h>
#include <mm/heap.h>

/*
 * Test that a file can be found by name.
 */

void kernel_test(void) {
    ktest_start("fs/lookup");
    minixfs_init(disk_get_current());
    minixfs_mount(minixfs_get_current());

    uint16_t found_ino = 0;
    int lookup_err = minixfs_lookup(minixfs_get_current(), MINIX_ROOT_INO, "test.txt", &found_ino);
    ktest_assert(lookup_err == 0,
            "lookup('test.txt') failed with %d", lookup_err);

    ktest_assert(found_ino == 2,
            "Inode mismatch: expected 2, got %u",
            (unsigned)found_ino);

    minixfs_unmount(minixfs_get_current());

    ktest_passed();
}
