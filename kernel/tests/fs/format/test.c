// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <fs/minix.h>
#include <ktest.h>
#include <mm/heap.h>

#define INODES_PER_BLOCK (MINIX_BLOCK_SIZE / sizeof(minix_inode_t))
#define SECTORS_PER_BLOCK (MINIX_BLOCK_SIZE / DISK_SECTOR_SIZE)

void kernel_test(void) {
    ktest_start("fs/format");

    disk_t* disk = disk_get_current();

    errno_t err = minixfs_format(disk);
    ktest_assert_errno(err, "minixfs_format");

    // Get superblock
    uint8_t* sector_buf = kmalloc(DISK_SECTOR_SIZE);
    ktest_assert(sector_buf != NULL, "kmalloc failed");

    err = disk_read_sector(disk, 2, sector_buf);
    ktest_assert_errno(err, "disk_read_sector(superblock)");

    minix_superblock_t* sb = (minix_superblock_t*)sector_buf;

    ktest_assert(sb->s_magic == MINIX_MAGIC,
            "Wrong magic: expected 0x%x, got 0x%x",
            (unsigned)MINIX_MAGIC, (unsigned)sb->s_magic);

    ktest_assert(sb->s_log_zone_size == 0,
            "Wrong log_zone_size: expected 0, got %u",
            (unsigned)sb->s_log_zone_size);

    ktest_assert(sb->s_state == 1,
            "Wrong state: expected 1 (clean), got %u",
            (unsigned)sb->s_state);

    ktest_assert(sb->s_ninodes > 0, "s_ninodes must be > 0");
    ktest_assert(sb->s_nzones > 0, "s_nzones must be > 0");
    ktest_assert(sb->s_max_size > 0, "s_max_size must be > 0");

    // Bitmap blocks must cover all inodes/zones
    unsigned imap_needed = (sb->s_ninodes + MINIX_BLOCK_SIZE * 8 - 1) / (MINIX_BLOCK_SIZE * 8);
    ktest_assert(sb->s_imap_blocks == imap_needed,
            "s_imap_blocks should be %u for %u inodes, got %u",
            imap_needed, (unsigned)sb->s_ninodes, (unsigned)sb->s_imap_blocks);

    unsigned inode_table_blocks = (sb->s_ninodes + INODES_PER_BLOCK - 1) / INODES_PER_BLOCK;
    unsigned min_firstdatazone = 2 + sb->s_imap_blocks + sb->s_zmap_blocks + inode_table_blocks;
    ktest_assert(sb->s_firstdatazone >= min_firstdatazone,
            "s_firstdatazone %u is too small: need at least %u (2+imap+zmap+itable)",
            (unsigned)sb->s_firstdatazone, min_firstdatazone);

    ktest_assert(sb->s_firstdatazone < sb->s_nzones,
            "s_firstdatazone (%u) must be < s_nzones (%u)",
            (unsigned)sb->s_firstdatazone, (unsigned)sb->s_nzones);

    unsigned data_zones = sb->s_nzones - sb->s_firstdatazone;
    unsigned zmap_needed = (data_zones + MINIX_BLOCK_SIZE * 8 - 1) / (MINIX_BLOCK_SIZE * 8);
    ktest_assert(sb->s_zmap_blocks >= zmap_needed,
            "s_zmap_blocks %u is too small: need at least %u for %u data zones",
            (unsigned)sb->s_zmap_blocks, zmap_needed, data_zones);

    kfree(sector_buf);

    // Inode bitmap: root inode must be marked allocated
    uint8_t* imap_buf = kmalloc(DISK_SECTOR_SIZE);
    ktest_assert(imap_buf != NULL, "kmalloc failed");

    // Inode bitmap starts at block 2 = sector 4
    err = disk_read_sector(disk, 4, imap_buf);
    ktest_assert_errno(err, "disk_read_sector(imap)");

    ktest_assert((imap_buf[0] & 0x01) != 0,
            "inode bitmap bit 0 (root inode 1) must be set after format");

    kfree(imap_buf);

    // Verify root inode
    err = minixfs_init(disk);
    ktest_assert_errno(err, "minixfs_init");

    minixfs_t* fs = minixfs_get_current();
    err = minixfs_mount(fs);
    ktest_assert_errno(err, "minixfs_mount");

    minix_inode_t root_inode;
    err = minixfs_read_inode(fs, MINIX_ROOT_INO, &root_inode);
    ktest_assert_errno(err, "minixfs_read_inode(root)");

    ktest_assert(MINIX_ISDIR(root_inode.i_mode),
            "Root inode must be a directory");

    ktest_assert(root_inode.i_size >= 2 * sizeof(minix_dirent_t),
            "Root directory must contain at least . and ..");

    // Root directory must have . and .. pointing to root inode
    minix_dirent_t* entries = kmalloc(root_inode.i_size);
    ktest_assert(entries != NULL, "kmalloc failed");

    size_t bytes;
    err = minixfs_read_file(fs, &root_inode, entries, 0, root_inode.i_size, &bytes);
    ktest_assert_errno(err, "minixfs_read_file(root)");
    ktest_assert((uint32_t)bytes == root_inode.i_size,
            "Failed to read root directory contents");

    unsigned num_entries = root_inode.i_size / sizeof(minix_dirent_t);
    bool found_dot = false;
    bool found_dotdot = false;

    for (unsigned i = 0; i < num_entries; i++) {
        if (entries[i].inode == 0) {
            continue;
        }
        if (entries[i].name[0] == '.' && entries[i].name[1] == '\0') {
            ktest_assert(entries[i].inode == MINIX_ROOT_INO,
                    "'.' must point to root inode (%u), got %u",
                    (unsigned)MINIX_ROOT_INO, (unsigned)entries[i].inode);
            found_dot = true;
        } else if (
                entries[i].name[0] == '.'
                && entries[i].name[1] == '.'
                && entries[i].name[2] == '\0') {
            ktest_assert(entries[i].inode == MINIX_ROOT_INO,
                    "'..' must point to root inode (%u), got %u",
                    (unsigned)MINIX_ROOT_INO, (unsigned)entries[i].inode);
            found_dotdot = true;
        }
    }

    ktest_assert(found_dot, "Root directory missing '.' entry");
    ktest_assert(found_dotdot, "Root directory missing '..' entry");

    kfree(entries);

    ktest_passed();
}
