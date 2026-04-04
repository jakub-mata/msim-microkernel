// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <fs/minix.h>
#include <ktest.h>
#include <ktest/minix.h>
#include <mm/heap.h>

/*
 * Test that a file can be read by inode.
 */

#define TEST_FILE_CONTENT "This is a test file for lookup.\n"

void kernel_test(void) {
    ktest_start("fs/read");
    minixfs_init(disk_get_current());
    minixfs_mount(minixfs_get_current());

    uint16_t found_ino = 0;
    int lookup_err = minixfs_lookup(minixfs_get_current(), MINIX_ROOT_INO, "test.txt", &found_ino);
    ktest_assert(lookup_err == 0,
            "lookup('test.txt') failed with %d", lookup_err);

    ktest_assert(found_ino == 2,
            "Inode mismatch: expected 2, got %u",
            (unsigned)found_ino);
    minix_inode_t file_inode;
    ktest_assert_errno(minixfs_read_inode(minixfs_get_current(), found_ino, &file_inode), "minixfs_read_inode");
    ktest_assert(MINIX_ISREG(file_inode.i_mode),
            "Inode is not a regular file (mode=0x%x)",
            (unsigned)file_inode.i_mode);

    char* read_buffer = kmalloc(file_inode.i_size + 1);

    ktest_assert(read_buffer != NULL, "kmalloc failed");
    size_t read_bytes;

    int read_err = minixfs_read_file(minixfs_get_current(), &file_inode, read_buffer, 0, file_inode.i_size, &read_bytes);
    ktest_assert_errno(read_err, "minixfs_read_file");
    ktest_assert(read_bytes == (size_t)file_inode.i_size,
            "Failed to read complete file content: expected %u bytes, got %u",
            (unsigned)file_inode.i_size, (unsigned)read_bytes);

    read_buffer[read_bytes] = '\0';
    for (size_t i = 0; i < sizeof(TEST_FILE_CONTENT); i++) {
        ktest_assert(read_buffer[i] == TEST_FILE_CONTENT[i],
                "File content mismatch at byte %u: expected 0x%x, got 0x%x",
                i, (unsigned char)TEST_FILE_CONTENT[i], (unsigned char)read_buffer[i]);
    }

    kfree(read_buffer);

    minixfs_unmount(minixfs_get_current());

    ktest_passed();
}
