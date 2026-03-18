// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <fs/minix.h>
#include <ktest.h>
#include <ktest/minix.h>
#include <mm/heap.h>

/*
 * Test that files can be created in the root directory and found by lookup.
 * Also verifies that looking up a non-existent file fails.
 */

void kernel_test(void) {
    ktest_start("fs/create");

    minixfs_t* fs = ktest_minixfs_format_and_mount(disk_get_current());

    /* Create a file in the root directory */
    uint16_t file_ino = 0;
    int create_err = minixfs_create_file(fs, MINIX_ROOT_INO, "hello.txt",
            MINIX_S_IFREG | MINIX_S_IRWXU, &file_ino);
    ktest_assert(create_err == 0,
            "minixfs_create_file failed with %d", create_err);
    ktest_assert(file_ino != 0,
            "create returned inode number 0");

    /* Look up the file and check the inode number matches */
    uint16_t found_ino = 0;
    int lookup_err = minixfs_lookup(fs, MINIX_ROOT_INO, "hello.txt", &found_ino);
    ktest_assert(lookup_err == 0,
            "lookup('hello.txt') failed with %d", lookup_err);
    ktest_assert(found_ino == file_ino,
            "Inode mismatch: create returned %u, lookup found %u",
            (unsigned)file_ino, (unsigned)found_ino);

    /* Read the inode and verify it is a regular file */
    minix_inode_t* inode = kmalloc(sizeof(minix_inode_t));
    ktest_assert(inode != NULL, "kmalloc failed");

    errno_t err = minixfs_read_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_read_inode");
    ktest_assert(MINIX_ISREG(inode->i_mode),
            "Created inode is not a regular file (mode=0x%x)",
            (unsigned)inode->i_mode);

    /* Looking up a non-existent file must fail */
    uint16_t no_ino = 0;
    lookup_err = minixfs_lookup(fs, MINIX_ROOT_INO, "nonexistent.txt", &no_ino);
    ktest_assert(lookup_err != 0,
            "lookup of non-existent file should fail, but returned %d", lookup_err);

    kfree(inode);
    minixfs_unmount(fs);

    ktest_passed();
}
