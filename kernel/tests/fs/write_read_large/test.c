// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <fs/minix.h>
#include <ktest.h>
#include <ktest/minix.h>
#include <mm/heap.h>

/*
 * Test writing and reading a file whose size spans multiple filesystem blocks.
 * 2 KB = 2 blocks, so two separate zones must be allocated and both round-trips
 * through the disk must succeed.
 */

#define LARGE_SIZE (MINIX_BLOCK_SIZE * 2)

void kernel_test(void) {
    ktest_start("fs/write_read_large");

    minixfs_t* fs = ktest_minixfs_format_and_mount(disk_get_current());

    uint8_t* write_buf = kmalloc(LARGE_SIZE);
    ktest_assert(write_buf != NULL, "kmalloc(write_buf) failed");

    for (int i = 0; i < LARGE_SIZE; i++) {
        write_buf[i] = (uint8_t)(i & 0xFF);
    }

    /* Create the file */
    uint16_t file_ino = 0;
    int create_err = minixfs_create_file(fs, MINIX_ROOT_INO, "large.bin",
            MINIX_S_IFREG | MINIX_S_IRWXU, &file_ino);
    ktest_assert(create_err == 0,
            "minixfs_create_file failed with %d", create_err);

    /* Load inode and write */
    minix_inode_t* inode = kmalloc(sizeof(minix_inode_t));
    ktest_assert(inode != NULL, "kmalloc(inode) failed");

    errno_t err = minixfs_read_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_read_inode (before write)");

    size_t written;
    err = minixfs_write_file(fs, inode, write_buf, 0, LARGE_SIZE, &written);
    ktest_assert_errno(err, "minixfs_write_file");
    ktest_assert(written == LARGE_SIZE,
            "minixfs_write_file returned %d, expected %d",
            written, LARGE_SIZE);

    /* Persist the updated inode */
    err = minixfs_write_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_write_inode");

    /* Re-read the inode, then read the data back */
    err = minixfs_read_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_read_inode (before read)");

    uint8_t* read_buf = kmalloc(LARGE_SIZE);
    ktest_assert(read_buf != NULL, "kmalloc(read_buf) failed");

    size_t nread;
    err = minixfs_read_file(fs, inode, read_buf, 0, LARGE_SIZE, &nread);
    ktest_assert_errno(err, "minixfs_read_file");
    ktest_assert(nread == LARGE_SIZE,
            "minixfs_read_file returned %d, expected %d",
            nread, LARGE_SIZE);

    for (int i = 0; i < LARGE_SIZE; i++) {
        ktest_assert(read_buf[i] == write_buf[i],
                "Data mismatch at byte %d: expected 0x%02x, got 0x%02x",
                i, (unsigned)write_buf[i], (unsigned)read_buf[i]);
    }

    kfree(write_buf);
    kfree(read_buf);
    kfree(inode);
    minixfs_unmount(fs);

    ktest_passed();
}
