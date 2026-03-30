// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <fs/minix.h>
#include <ktest.h>
#include <ktest/minix.h>
#include <mm/heap.h>

/*
 * Verifies that non-zero offsets are handled correctly.
 */

static const char CHUNK_A[] = "FIRST_CHUNK";
static const char CHUNK_B[] = "SECOND_CHUNK";

#define OFFSET_A 0
#define OFFSET_B 512 /* well inside the first block but past chunk A */

#define SIZE_A (sizeof(CHUNK_A))
#define SIZE_B (sizeof(CHUNK_B))

void kernel_test(void) {
    ktest_start("fs/write_read_offset");

    minixfs_t* fs = ktest_minixfs_format_and_mount(disk_get_current());

    /* Create file */
    uint16_t file_ino = 0;
    errno_t create_err = minixfs_create_file(fs, MINIX_ROOT_INO, "offset.txt",
            MINIX_S_IFREG | MINIX_S_IRWXU, &file_ino);
    ktest_assert(create_err == 0,
            "minixfs_create_file failed with %d", create_err);

    minix_inode_t* inode = kmalloc(sizeof(minix_inode_t));
    ktest_assert(inode != NULL, "kmalloc failed");

    /* Write chunk A at offset 0 */
    errno_t err = minixfs_read_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_read_inode (before write A)");

    size_t written;
    err = minixfs_write_file(fs, inode, CHUNK_A, OFFSET_A, SIZE_A, &written);
    ktest_assert_errno(err, "minixfs_write_file (chunk A)");
    ktest_assert(written == SIZE_A,
            "write chunk A: returned %d, expected %u", written, (unsigned)SIZE_A);

    err = minixfs_write_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_write_inode (after write A)");

    /* Write chunk B at OFFSET_B */
    err = minixfs_read_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_read_inode (before write B)");

    err = minixfs_write_file(fs, inode, CHUNK_B, OFFSET_B, SIZE_B, &written);
    ktest_assert_errno(err, "minixfs_write_file (chunk B)");
    ktest_assert(written == SIZE_B,
            "write chunk B: returned %d, expected %u", written, (unsigned)SIZE_B);

    err = minixfs_write_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_write_inode (after write B)");

    /* Read chunk A back and verify */
    char* read_buf = kmalloc(SIZE_B); /* SIZE_B >= SIZE_A */
    ktest_assert(read_buf != NULL, "kmalloc failed");

    err = minixfs_read_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_read_inode (before read A)");

    size_t nread;
    err = minixfs_read_file(fs, inode, read_buf, OFFSET_A, SIZE_A, &nread);
    ktest_assert_errno(err, "minixfs_read_file (chunk A)");
    ktest_assert(nread == SIZE_A,
            "read chunk A: returned %d, expected %u", nread, (unsigned)SIZE_A);

    for (size_t i = 0; i < SIZE_A; i++) {
        ktest_assert(read_buf[i] == CHUNK_A[i],
                "chunk A mismatch at byte %u: expected 0x%x, got 0x%x",
                (unsigned)i,
                (unsigned char)CHUNK_A[i],
                (unsigned char)read_buf[i]);
    }

    /* Read chunk B back and verify */
    err = minixfs_read_inode(fs, file_ino, inode);
    ktest_assert_errno(err, "minixfs_read_inode (before read B)");

    err = minixfs_read_file(fs, inode, read_buf, OFFSET_B, SIZE_B, &nread);
    ktest_assert(nread == SIZE_B,
            "read chunk B: returned %d, expected %u", nread, (unsigned)SIZE_B);

    for (size_t i = 0; i < SIZE_B; i++) {
        ktest_assert(read_buf[i] == CHUNK_B[i],
                "chunk B mismatch at byte %u: expected 0x%x, got 0x%x",
                (unsigned)i,
                (unsigned char)CHUNK_B[i],
                (unsigned char)read_buf[i]);
    }

    kfree(inode);
    kfree(read_buf);
    minixfs_unmount(fs);

    ktest_passed();
}
