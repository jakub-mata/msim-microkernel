// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <fs/minix.h>
#include <ktest.h>
#include <ktest/minix.h>
#include <mm/heap.h>

/*
 * Test writing and reading a file large enough to require the single-indirect
 * zone pointer.
 */

#define INDIRECT_SIZE (MINIX_BLOCK_SIZE * 8)

void kernel_test(void) {
    ktest_start("fs/write_read_indirect");

    minixfs_t* fs = ktest_minixfs_format_and_mount(disk_get_current());

    uint8_t* write_buf = kmalloc(INDIRECT_SIZE);
    uint8_t* read_buf = kmalloc(INDIRECT_SIZE);
    ktest_assert(write_buf != NULL && read_buf != NULL, "kmalloc failed");

    for (int i = 0; i < INDIRECT_SIZE; i++) {
        write_buf[i] = (uint8_t)(i & 0xFF);
    }

    /* Create file */
    uint16_t file_ino = 0;
    errno_t create_err = minixfs_create_file(fs, MINIX_ROOT_INO, "indirect.bin",
            MINIX_S_IFREG | MINIX_S_IRWXU, &file_ino);
    ktest_assert(create_err == 0,
            "minixfs_create_file failed with %d", create_err);

    minix_inode_t* inode = kmalloc(sizeof(minix_inode_t));
    ktest_assert(inode != NULL, "kmalloc(inode) failed");

    /* Write 8 KB */
    errno_t err = minixfs_read_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_read_inode (before write)");

    size_t written;
    err = minixfs_write_file(fs, inode, write_buf, 0, INDIRECT_SIZE, &written);
    ktest_assert_errno(err, "minixfs_write_file");
    ktest_assert(written == INDIRECT_SIZE,
            "minixfs_write_file returned %d, expected %d",
            written, INDIRECT_SIZE);

    err = minixfs_write_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_write_inode");

    /* Verify the file size was updated */
    err = minixfs_read_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_read_inode (size check)");
    ktest_assert((uint32_t)inode->i_size == INDIRECT_SIZE,
            "inode size is %u, expected %d",
            (unsigned)inode->i_size, INDIRECT_SIZE);

    /* Read back and compare */
    size_t nread;
    err = minixfs_read_file(fs, inode, read_buf, 0, INDIRECT_SIZE, &nread);
    ktest_assert_errno(err, "minixfs_read_file");
    ktest_assert(nread == INDIRECT_SIZE,
            "minixfs_read_file returned %d, expected %d",
            nread, INDIRECT_SIZE);

    for (int i = 0; i < INDIRECT_SIZE; i++) {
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
