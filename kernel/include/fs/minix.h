// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#ifndef _FS_MINIX_H
#define _FS_MINIX_H

#include <adt/bitmap.h>
#include <drivers/disk.h>
#include <errno.h>
#include <types.h>

#define MINIX_MAGIC 0x137F //  MinixFS v1 magic number
#define MINIX_BLOCK_SIZE (2 * DISK_SECTOR_SIZE) // 1KB blocks (2 sectors)
#define MINIX_NAME_LEN 14 // Max filename length

#define MINIX_ROOT_INO 1 // Root directory inode number

typedef struct {
    uint16_t s_ninodes; // Number of inodes
    uint16_t s_nzones; // Number of data zones
    uint16_t s_imap_blocks; // Inode bitmap blocks
    uint16_t s_zmap_blocks; // Zone bitmap blocks
    uint16_t s_firstdatazone; // First data zone
    uint16_t s_log_zone_size; // log2(block_size/1024)
    uint32_t s_max_size; // Maximum file size
    uint16_t s_magic; // Magic number
    uint16_t s_state; // Filesystem state
} minix_superblock_t;

typedef struct {
    uint16_t i_mode; // File mode (type + permissions)
    uint16_t i_uid; // User ID (unused)
    uint32_t i_size; // File size in bytes
    uint32_t i_time; // Modification time (unused)
    uint8_t i_gid; // Group ID (unused)
    uint8_t i_nlinks; // Number of links
    uint16_t i_zone[9]; // Data zone pointers
                        // [0-6]: direct zones
                        // [7]: indirect zone
                        // [8]: double indirect zone
} minix_inode_t;

typedef struct {
    uint16_t inode; // Inode number (0 = unused entry)
    char name[MINIX_NAME_LEN]; // Filename (not null-terminated if exactly 14 chars)
} minix_dirent_t;

// File mode bits
#define MINIX_S_IFMT 0170000 // File type mask
#define MINIX_S_IFREG 0100000 // Regular file
#define MINIX_S_IFDIR 0040000 // Directory
#define MINIX_S_IFCHR 0020000 // Character device
#define MINIX_S_IFBLK 0060000 // Block device

// Permission bits
#define MINIX_S_ISUID 0004000 // Set UID
#define MINIX_S_ISGID 0002000 // Set GID
#define MINIX_S_ISVTX 0001000 // Sticky bit
#define MINIX_S_IRWXU 0000700 // User rwx
#define MINIX_S_IRUSR 0000400 // User read
#define MINIX_S_IWUSR 0000200 // User write
#define MINIX_S_IXUSR 0000100 // User execute
#define MINIX_S_IRWXG 0000070 // Group rwx
#define MINIX_S_IRGRP 0000040 // Group read
#define MINIX_S_IWGRP 0000020 // Group write
#define MINIX_S_IXGRP 0000010 // Group execute
#define MINIX_S_IRWXO 0000007 // Other rwx
#define MINIX_S_IROTH 0000004 // Other read
#define MINIX_S_IWOTH 0000002 // Other write
#define MINIX_S_IXOTH 0000001 // Other execute

#define MINIX_ISREG(m) (((m) & MINIX_S_IFMT) == MINIX_S_IFREG)
#define MINIX_ISDIR(m) (((m) & MINIX_S_IFMT) == MINIX_S_IFDIR)
#define MINIX_ISCHR(m) (((m) & MINIX_S_IFMT) == MINIX_S_IFCHR)
#define MINIX_ISBLK(m) (((m) & MINIX_S_IFMT) == MINIX_S_IFBLK)

typedef struct {
    disk_t* disk; // Disk device
    minix_superblock_t sb; // Cached superblock
    bitmap_t imap; // Inode bitmap
    bitmap_t zmap; // Zone bitmap
    uint8_t* imap_data; // Inode bitmap storage
    uint8_t* zmap_data; // Zone bitmap storage
} minixfs_t;

errno_t minixfs_init(disk_t* disk);
minixfs_t* minixfs_get_current(void);

errno_t minixfs_mount(minixfs_t* fs);
void minixfs_unmount(minixfs_t* fs);

errno_t minixfs_format(disk_t* disk);

errno_t minixfs_lookup(minixfs_t* fs, uint16_t dir_ino, const char* name,
        uint16_t* result_ino);

errno_t minixfs_read_inode(minixfs_t* fs, uint16_t ino, minix_inode_t* inode);

errno_t minixfs_read_file(minixfs_t* fs, minix_inode_t* inode, void* buffer,
        uint32_t offset, uint32_t size, size_t* bytes_read);

// --- Extension functions ---

errno_t minixfs_write_inode(minixfs_t* fs, uint16_t ino, const minix_inode_t* inode);

errno_t minixfs_create_file(minixfs_t* fs, uint16_t dir_ino, const char* name,
        uint16_t mode, uint16_t* new_ino);
errno_t minixfs_write_file(minixfs_t* fs, minix_inode_t* inode,
        const void* buffer, uint32_t offset, uint32_t size, size_t* bytes_written);

errno_t minixfs_mkdir(minixfs_t* fs, uint16_t dir_ino, const char* name,
        uint16_t mode, uint16_t* new_ino);

#endif // _FS_MINIX_H
