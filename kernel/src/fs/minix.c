// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <errno.h>
#include <fs/minix.h>
#include <mm/heap.h>

#define UNMOUNT_CLEAN 1
/**
 * 1st block (Sector 0 and 1) ==> Bootloader
 * 2nd block (Sector 2 and 3) ==> Superblock
 * 3rd block (Sector 4 and 5...) ==> IMAP
 */
#define MINIXFS_SB_SECTOR 2
#define MINIXFS_IMAP_SECTOR 4
#define SECTORS_PER_BLOCK (MINIX_BLOCK_SIZE / DISK_SECTOR_SIZE)

/**
 * Constants for formatting
 */
#define IMAP_BLOCKS 1
#define ZMAP_BLOCKS 1
#define ITBL_BLOCKS 2
#define MAX_INODES 64

static minixfs_t curr_minix_fs;

inline static void read_block(disk_t* disk, uint32_t first_sector, void* storage) {
    uintptr_t storage_cp = (uintptr_t)storage;
    disk_read_sector(disk, first_sector, (void*)storage_cp);
    storage_cp += DISK_SECTOR_SIZE;
    first_sector++;
    disk_read_sector(disk, first_sector, (void*)storage_cp);
}

static void read_blocks(disk_t* disk, uint32_t first_sector, void* storage, int block_count) {
    uintptr_t storage_cp = (uintptr_t)storage;
    for (int i = 0; i < block_count; ++i) {
        read_block(disk, first_sector, (void*)storage_cp);
        first_sector += SECTORS_PER_BLOCK;
        storage_cp += MINIX_BLOCK_SIZE;
    }
}

inline static void write_block(disk_t* disk, uint32_t sector, const void* storage) {
    disk_write_sector(disk, sector, storage);
    const void* storage_pp = (const void*)((uintptr_t)storage + DISK_SECTOR_SIZE);
    sector++;
    disk_write_sector(disk, sector, storage_pp);
}
/*
static void write_blocks(disk_t* disk, uint32_t sector, const void* storage, int block_count) {
    for (int i = 0; i < block_count; ++i) {
        const void* storage_pp = (const void*)((uintptr_t)storage + block_count * MINIX_BLOCK_SIZE);
        write_block(disk, sector, storage_pp);
        sector += SECTORS_PER_BLOCK;
    }
}
*/
/**
 * Allocates buffer of DISK_SECTOR_SIZE (might ENOMEM), cast the beginning
 * of to minix_superblock_t.
 */
static errno_t minix_fetch_superblock(disk_t* disk, minix_superblock_t* sb) {
    void* buffer = kmalloc(DISK_SECTOR_SIZE);
    // Only called at start-up, safe to panic
    if (buffer == NULL) {
        return ENOMEM;
    }
    disk_read_sector(disk, MINIXFS_SB_SECTOR, buffer);
    *sb = *(minix_superblock_t*) buffer;
    kfree(buffer);
    return EOK;
}

/**
 * Allocates buffer of DISK_SECTOR_SIZE * SECTORS_PER_BLOCK * block_amount (returns
 * ENOMEM if buffer fails) and calls bitmap_init.
 */
inline static errno_t minix_fetch_bitmap(disk_t* disk, bitmap_t* bitmap, uint32_t sector, int block_amount) {
    void* storage = kmalloc(MINIX_BLOCK_SIZE * block_amount);
    if (storage == NULL) {
        return ENOMEM;
    }
    read_blocks(disk, sector, storage, block_amount);
    bitmap_init(bitmap, MINIX_BLOCK_SIZE * block_amount, storage);
    return EOK;
}

inline static bool is_sb_valid(minix_superblock_t* sb) {
    // Require log_zone_size == 0 to force correctly sized blocks (per assignment)
    return sb->s_magic == MINIX_MAGIC && sb->s_log_zone_size == 0;
}
inline static bool was_cleanly_unmounted(minix_superblock_t* sb) {
    return sb->s_state == UNMOUNT_CLEAN;
}

/**
 * Initialize the MinixFS filesystem on top of a disk.
 *
 * Called once at system boot. The function is expected to cache information
 * from the superblock etc. (the function shall not modify the filesystem
 * in any way).
 */
errno_t minixfs_init(disk_t* disk) {
    panic_if(disk == NULL, "Received NULL when disk_t* expected.");
    curr_minix_fs.disk = disk;
    return minixfs_mount(&curr_minix_fs);
}

/**
 * Get current file system instance used by the system.
 */
minixfs_t* minixfs_get_current(void) {
    return &curr_minix_fs;
}

static errno_t bitmaps_init(minixfs_t* fs) {
    errno_t imap_err = minix_fetch_bitmap(
        fs->disk, 
        &fs->imap, 
        MINIXFS_IMAP_SECTOR,
        fs->sb.s_imap_blocks
    );
    if (imap_err != EOK) {
        return imap_err;
    }
    fs->imap_data = fs->imap.data;

    int zmap_sector = MINIXFS_IMAP_SECTOR + fs->sb.s_imap_blocks * SECTORS_PER_BLOCK;
    errno_t zmap_err = minix_fetch_bitmap(
        fs->disk,
        &fs->zmap,
        zmap_sector,
        fs->sb.s_zmap_blocks
    );
    if (zmap_err != EOK) {
        return zmap_err;
    }
    fs->zmap_data = fs->zmap.data;
    return EOK;
}

/**
 * Mount an existing MinixFS filesystem from disk.
 */
errno_t minixfs_mount(minixfs_t* fs) { 
    panic_if(fs == NULL || fs->disk == NULL, "Received null when disk_t* expected.");

    // Fetch && Validate the Superblock
    errno_t err = minix_fetch_superblock(fs->disk, &fs->sb);
    if (err != EOK) {
        return err;
    }
    if (!is_sb_valid(&fs->sb) || !was_cleanly_unmounted(&fs->sb)) {
        return EDISK;
    } 
    
    // Fetch && Initiate bitmaps
    errno_t bm_err = bitmaps_init(fs);
    if (bm_err != EOK) {
        return bm_err;
    }
    return EOK;
}

static void indicate_successful_unmounting(minixfs_t* fs) {
    fs->sb.s_state = UNMOUNT_CLEAN;
    disk_write_sector(fs->disk, MINIXFS_SB_SECTOR, &fs->sb);
    // Will write the superblock plus some garbage afterwards, should be fine
}

/**
 * Unmount the MinixFS filesystem and release any associated resources.
 */
void minixfs_unmount(minixfs_t* fs) {
    // Release bitmaps
    kfree(fs->imap_data);
    kfree(fs->zmap_data);
    // disk_t not freed, might be used elsewhere
    indicate_successful_unmounting(fs);
}

static errno_t setup_superblock(disk_t* disk) {
    int metadata_blocks = 1 // Bootloader
        + 1                 // Superblock
        + IMAP_BLOCKS
        + ZMAP_BLOCKS
        + ITBL_BLOCKS;
    int nzones = (disk_get_size(disk) / MINIX_BLOCK_SIZE);
    if (nzones - metadata_blocks <= 0) {
        dprintk("Disk not large enough for minixfs format");
        return EDISK;
    }
    int firstdatazone = metadata_blocks; // Counting from zero
    const minix_superblock_t sb = {
        .s_ninodes = MAX_INODES,
        .s_nzones = nzones,
        .s_imap_blocks = IMAP_BLOCKS,
        .s_zmap_blocks = ZMAP_BLOCKS,
        .s_firstdatazone = firstdatazone,
        .s_magic = MINIX_MAGIC,
        .s_state = 1
    };
    disk_write_sector(disk, MINIXFS_SB_SECTOR, &sb);
    return EOK;
}

inline static void format_block(disk_t* disk, uint32_t sector) {
    int null_space[MINIX_BLOCK_SIZE / sizeof(int)] = {0};
    write_block(disk, sector, null_space);
}

/**
 * Format the given disk with a new MinixFS filesystem.
 *
 * This should write all the control blocks and fill the superblock with
 * appropriate values. After this call, the disk should be ready to be mounted
 * and used.
 */
errno_t minixfs_format(disk_t* disk) {
    errno_t err = setup_superblock(disk);
    if (err != EOK) {
        return err;
    }
    
    // Format all metadata blocks after the superblock (IMAP, ZMAP, Inodes)
    uint32_t total_metadata_sectors = (IMAP_BLOCKS + ZMAP_BLOCKS + ITBL_BLOCKS) * SECTORS_PER_BLOCK;
    for (uint32_t i = 0; i < total_metadata_sectors; i += SECTORS_PER_BLOCK) {
        format_block(disk, MINIXFS_IMAP_SECTOR + i);
    }

    // Leave data be (a sneaky backdoor for data extraction)
    return EOK;
}

/** Look up a name in a directory and return the inode number of the corresponding entry.
 *
 * @param fs Filesystem instance.
 * @param dir_ino Inode number of the directory to search in.
 * @param name Name of the entry to look up (null-terminated string if applicable).
 * @param result_ino Output parameter to receive the inode number of the found entry.
 */
errno_t minixfs_lookup(minixfs_t* fs, uint16_t dir_ino, const char* name,
        uint16_t* result_ino) {
    return ENOIMPL;
}

/**
 * Read the inode with the given number from disk into the provided structure.
 */
errno_t minixfs_read_inode(minixfs_t* fs, uint16_t ino, minix_inode_t* inode) {
    return ENOIMPL;
}

/** Read data from a file represented by the given inode into the provided buffer.
 *
 * @param fs Filesystem instance.
 * @param inode Inode of the file to read from.
 * @param buffer Buffer to read the data into.
 * @param offset Byte offset in the file to start reading from.
 * @param size Number of bytes to read.
 */
errno_t minixfs_read_file(minixfs_t* fs, minix_inode_t* inode, void* buffer,
        uint32_t offset, uint32_t size, size_t* bytes_read) {
    return ENOIMPL;
}

/*
 * Methods below are part of an extra points task, so you can choose to
 * implement them after finishing the main part. They are not required for basic
 * filesystem functionality, but they will allow you to create directories and
 * delete files, which can be useful for testing and usability.
 */

/**
 * Write the given inode structure to disk at the location corresponding to the
 * given inode number.
 */
errno_t minixfs_write_inode(minixfs_t* fs, uint16_t ino, const minix_inode_t* inode) {
    return ENOIMPL;
}

/** Create a new file with the given name and mode in the specified directory.
 *
 * @param fs Filesystem instance.
 * @param dir_ino Number of the directory to create the file in.
 * @param name Name of the new file (null-terminated string if applicable).
 * @param mode File mode (permissions and type).
 * @param new_ino Output parameter to receive the inode number of the newly created file.
 */
errno_t minixfs_create_file(minixfs_t* fs, uint16_t dir_ino, const char* name,
        uint16_t mode, uint16_t* new_ino) {
    return ENOIMPL;
}

/** Write data to a file represented by the given inode from the provided buffer.
 *
 * @param fs Filesystem instance.
 * @param inode Inode of the file to write to.
 * @param buffer Buffer containing the data to write.
 * @param offset Byte offset in the file to start writing to.
 * @param size Number of bytes to write.
 */
errno_t minixfs_write_file(minixfs_t* fs, minix_inode_t* inode,
        const void* buffer, uint32_t offset, uint32_t size, size_t* bytes_written) {
    return ENOIMPL;
}

/** Create a new directory with the given name and mode in the specified directory.
 *
 * @param fs Filesystem instance.
 * @param dir_ino Number of the directory to create the new directory in.
 * @param name Name of the new directory (null-terminated string if applicable).
 * @param mode Directory mode (permissions and type).
 * @param new_ino Output parameter to receive the inode number of the newly created directory.
 */
errno_t minixfs_mkdir(minixfs_t* fs, uint16_t dir_ino, const char* name,
        uint16_t mode, uint16_t* new_ino) {
    return ENOIMPL;
}
