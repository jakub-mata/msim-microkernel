// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <fs/minix.h>
#include <ktest.h>
#include <ktest/minix.h>
#include <mm/heap.h>

/*
 * Filesystem stress test.
 *
 * Creates as many files as the filesystem supports (s_ninodes - 1, since inode
 * 1 is the root directory), writes a unique data pattern to each, then reads
 * every file back and verifies its contents byte-for-byte.
 *
 */

#define DATA_SIZE 16

static void make_name(unsigned int i, char* buf) {
    buf[0] = 'f';
    buf[1] = '0' + (i / 100) % 10;
    buf[2] = '0' + (i / 10) % 10;
    buf[3] = '0' + i % 10;
    buf[4] = '\0';
}

static void make_data(unsigned int i, uint8_t* buf) {
    for (int j = 0; j < DATA_SIZE; j++) {
        buf[j] = (uint8_t)((i + j) & 0xFF);
    }
}

void kernel_test(void) {
    ktest_start("fs/stress");

    minixfs_t* fs = ktest_minixfs_format_and_mount(disk_get_current());

    /*
     * Derive how many files we can create.  Inode 1 is the root directory so
     * it is already consumed; every remaining inode can hold one file.
     */
    unsigned int max_files = fs->sb.s_ninodes - 1;
    printk("s_ninodes=%u, creating %u files\n", fs->sb.s_ninodes, max_files);

    uint16_t* inodes = kmalloc(max_files * sizeof(uint16_t));
    ktest_assert(inodes != NULL, "kmalloc(inodes) failed");

    uint8_t* write_buf = kmalloc(DATA_SIZE);
    uint8_t* read_buf = kmalloc(DATA_SIZE);
    minix_inode_t* inode = kmalloc(sizeof(minix_inode_t));
    ktest_assert(write_buf != NULL && read_buf != NULL && inode != NULL,
            "kmalloc failed");

    printk("Phase 1: starting file creation\n");
    char name[6];
    for (unsigned int i = 0; i < max_files; i++) {
        make_name(i, name);

        if (i % 50 == 0) {
            printk("  Phase 1: creating file %u / %u\n", i, max_files);
        }

        uint16_t ino = 0;
        int ret = minixfs_create_file(fs, MINIX_ROOT_INO, name,
                MINIX_S_IFREG | MINIX_S_IRWXU, &ino);
        if (ret != 0) {
            printk("  Phase 1: create_file(%s) failed, ret=%d at i=%u\n",
                    name, ret, i);
        }
        ktest_assert(ret == 0,
                "file %u ('%s'): create failed with %d", i, name, ret);
        if (ino == 0) {
            printk("  Phase 1: got ino=0 for file %u ('%s')\n", i, name);
        }
        ktest_assert(ino != 0,
                "file %u ('%s'): got inode 0", i, name);

        inodes[i] = ino;
    }
    printk("Phase 1 done: created %u files\n", max_files);

    errno_t err;

    printk("Phase 2: starting data writes\n");
    for (unsigned int i = 0; i < max_files; i++) {
        make_data(i, write_buf);

        if (i % 50 == 0) {
            printk("  Phase 2: writing file %u / %u (ino=%u)\n",
                    i, max_files, (unsigned)inodes[i]);
        }

        err = minixfs_read_inode(fs, inodes[i], inode);
        if (err != EOK) {
            printk("  Phase 2: read_inode failed at i=%u ino=%u err=%d\n",
                    i, (unsigned)inodes[i], err);
        }
        ktest_assert_errno(err, "phase 2: read_inode");

        size_t written;
        err = minixfs_write_file(fs, inode, write_buf, 0, DATA_SIZE, &written);
        ktest_assert_errno(err, "phase 2: write_file");
        if (written != DATA_SIZE) {
            printk("  Phase 2: write_file returned %d at i=%u\n", written, i);
        }
        ktest_assert(written == DATA_SIZE,
                "file %u: write returned %d, expected %d",
                i, written, DATA_SIZE);

        err = minixfs_write_inode(fs, inodes[i], inode);
        if (err != EOK) {
            printk("  Phase 2: write_inode failed at i=%u err=%d\n", i, err);
        }
        ktest_assert_errno(err, "phase 2: write_inode");
    }
    printk("Phase 2 done: wrote data to all files\n");

    printk("Phase 3: starting verification\n");
    for (unsigned int i = 0; i < max_files; i++) {
        make_data(i, write_buf);

        if (i % 50 == 0) {
            printk("  Phase 3: verifying file %u / %u (ino=%u)\n",
                    i, max_files, (unsigned)inodes[i]);
        }

        err = minixfs_read_inode(fs, inodes[i], inode);
        if (err != EOK) {
            printk("  Phase 3: read_inode failed at i=%u ino=%u err=%d\n",
                    i, (unsigned)inodes[i], err);
        }
        ktest_assert_errno(err, "phase 3: read_inode");

        size_t nread;
        errno_t err = minixfs_read_file(fs, inode, read_buf, 0, DATA_SIZE, &nread);
        ktest_assert_errno(err, "phase 3: read_file");
        if (nread != DATA_SIZE) {
            printk("  Phase 3: read_file returned %d at i=%u\n", nread, i);
        }
        ktest_assert(nread == DATA_SIZE,
                "file %u: read returned %d, expected %d",
                i, nread, DATA_SIZE);

        for (int j = 0; j < DATA_SIZE; j++) {
            if (read_buf[j] != write_buf[j]) {
                printk("  Phase 3: mismatch at i=%u j=%d exp=%x got=%x\n",
                        i, j, (unsigned)write_buf[j], (unsigned)read_buf[j]);
                ktest_assert(0,
                        "file %u byte %d: expected 0x%x, got 0x%x",
                        i, j, (unsigned)write_buf[j], (unsigned)read_buf[j]);
            }
        }
    }
    printk("Phase 3 done: verified all files\n");

    kfree(inodes);
    kfree(write_buf);
    kfree(read_buf);
    kfree(inode);
    minixfs_unmount(fs);

    ktest_passed();
}
