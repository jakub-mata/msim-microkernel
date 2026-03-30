// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <fs/minix.h>
#include <ktest.h>
#include <ktest/minix.h>
#include <mm/heap.h>

/*
 * Test writing a small buffer to a file and reading it back byte-for-byte.
 */

static const char WRITE_DATA[] = "Hello, kernel world!";
#define WRITE_SIZE (sizeof(WRITE_DATA))

void kernel_test(void) {
    ktest_start("fs/write_read");

    minixfs_t* fs = ktest_minixfs_format_and_mount(disk_get_current());

    /* Create the file */
    uint16_t file_ino = 0;
    errno_t create_err = minixfs_create_file(fs, MINIX_ROOT_INO, "data.txt",
            MINIX_S_IFREG | MINIX_S_IRWXU, &file_ino);
    ktest_assert(create_err == 0,
            "minixfs_create_file failed with %d", create_err);

    /* Load the inode and write data */
    minix_inode_t* inode = kmalloc(sizeof(minix_inode_t));
    ktest_assert(inode != NULL, "kmalloc failed");

    errno_t err = minixfs_read_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_read_inode (before write)");

    size_t written;
    err = minixfs_write_file(fs, inode, WRITE_DATA, 0, WRITE_SIZE, &written);
    ktest_assert_errno(err, "minixfs_write_file");
    ktest_assert(written == (int)WRITE_SIZE,
            "minixfs_write_file returned %d, expected %u",
            written, (unsigned)WRITE_SIZE);

    /* Persist the updated inode (write may have changed size/zones) */
    err = minixfs_write_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_write_inode");

    /* Re-read the inode to get the persisted state */
    err = minixfs_read_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_read_inode (before read)");

    /* Read the data back */
    char* read_buf = kmalloc(WRITE_SIZE);
    ktest_assert(read_buf != NULL, "kmalloc failed");

    size_t nread;
    err = minixfs_read_file(fs, inode, read_buf, 0, WRITE_SIZE, &nread);
    ktest_assert_errno(err, "minixfs_read_file");
    ktest_assert(nread == (int)WRITE_SIZE,
            "minixfs_read_file returned %d, expected %u",
            nread, (unsigned)WRITE_SIZE);

    for (size_t i = 0; i < WRITE_SIZE; i++) {
        ktest_assert(read_buf[i] == WRITE_DATA[i],
                "Data mismatch at byte %u: expected 0x%02x, got 0x%02x",
                (unsigned)i,
                (unsigned char)WRITE_DATA[i],
                (unsigned char)read_buf[i]);
    }

    kfree(inode);
    kfree(read_buf);
    minixfs_unmount(fs);

    ktest_passed();
}
