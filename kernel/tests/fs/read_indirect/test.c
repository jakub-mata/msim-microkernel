// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <fs/minix.h>
#include <ktest.h>
#include <ktest/minix.h>
#include <mm/heap.h>

/*
 * Test that a long file spanning into indirect blocks can be read correctly.
 */

#define BOUNDARY_OFFSET (7 * MINIX_BLOCK_SIZE)
#define READ_BEFORE 10
#define READ_SIZE 20
#define EXPECTED_CONTENT " and back\nLine 0113:"

void kernel_test(void) {
    ktest_start("fs/read_indirect");
    minixfs_init(disk_get_current());
    minixfs_mount(minixfs_get_current());

    uint16_t found_ino = 0;
    errno_t lookup_err = minixfs_lookup(minixfs_get_current(), MINIX_ROOT_INO, "test.txt", &found_ino);
    ktest_assert(lookup_err == 0,
            "lookup('test.txt') failed with %d", lookup_err);

    minix_inode_t file_inode;
    ktest_assert_errno(minixfs_read_inode(minixfs_get_current(), found_ino, &file_inode), "minixfs_read_inode");
    char buf[READ_SIZE];
    size_t read_bytes;
    errno_t err = minixfs_read_file(minixfs_get_current(), &file_inode,
            buf, BOUNDARY_OFFSET - READ_BEFORE, READ_SIZE, &read_bytes);
    ktest_assert_errno(err, "minixfs_read_file");
    ktest_assert(read_bytes == READ_SIZE,
            "Expected to read %d bytes across boundary, got %d", READ_SIZE, read_bytes);

    const char* expected = EXPECTED_CONTENT;
    for (int i = 0; i < READ_SIZE; i++) {
        ktest_assert(buf[i] == expected[i],
                "Mismatch at boundary+%d: expected 0x%x, got 0x%x",
                i - READ_BEFORE, (unsigned char)expected[i], (unsigned char)buf[i]);
    }

    minixfs_unmount(minixfs_get_current());

    ktest_passed();
}
