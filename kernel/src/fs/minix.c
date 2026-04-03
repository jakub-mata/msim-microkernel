// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <errno.h>
#include <fs/minix.h>
#include <fs/minix-persist.h>
#include <lib/string.h>
#include <mm/heap.h>

#define UNMOUNT_CLEAN 1
#define NDIRECT_BLOCKS 7
#define INDIRECT_IDX 7
#define DOUBLE_INDRCT_IDX 8
#define ZONE_UNALLOC 0
#define NINDIRECT_PTRS 512

static minixfs_t curr_minix_fs;

inline static void advance_buffer(void** buffer, int by) {
    *buffer = (void*)(((uintptr_t)*buffer) + by);
}

inline static minixfs_t mock_minixfs_create(disk_t* disk) {
    return (minixfs_t) {
        .disk = disk
    };
}

inline static uint32_t calculate_itbl_size(size_t ninodes) {
    uint32_t itbl_size = (ninodes / (MINIX_BLOCK_SIZE / sizeof(minix_inode_t)));
    if (ninodes % (MINIX_BLOCK_SIZE / sizeof(minix_inode_t)) != 0) {
        itbl_size++;
    }
    return itbl_size;
}

/**
 * Allocates buffer of DISK_SECTOR_SIZE (might ENOMEM), cast the beginning
 * of to minix_superblock_t.
 */
static errno_t minix_fetch_superblock(disk_t* disk, minix_superblock_t* sb) {
    void* buffer = kmalloc(MINIX_BLOCK_SIZE);
    // Only called at start-up, safe to panic
    if (buffer == NULL) {
        return ENOMEM;
    }
    minixfs_t mock_fs = mock_minixfs_create(disk);
    minix_read_block(&mock_fs, MINIXFS_SB_BLOCK, buffer);
    *sb = *(minix_superblock_t*)buffer;
    kfree(buffer);
    return EOK;
}

/**
 * Loads imap from disk and updates caches imap to match it.
 */
inline static errno_t minix_sync_imap(minixfs_t* fs) {
    void* storage = kmalloc(MINIX_BLOCK_SIZE * fs->sb.s_imap_blocks);
    if (storage == NULL) {
        return ENOMEM;
    }
    minix_read_nblocks(fs, MINIXFS_IMAP_BLOCK, fs->sb.s_imap_blocks, storage);
    fs->imap.data = storage;
    fs->imap_data = storage;
    fs->imap.length = MINIX_BLOCK_SIZE * fs->sb.s_imap_blocks;
    return EOK;
}

/**
 * Loads zmap from disk and updates caches imap to match it.
 */
inline static errno_t minix_sync_zmap(minixfs_t* fs) {
    void* storage = kmalloc(MINIX_BLOCK_SIZE * fs->sb.s_zmap_blocks);
    if (storage == NULL) {
        return ENOMEM;
    }
    minix_read_nblocks(fs, MINIXFS_IMAP_BLOCK + fs->sb.s_imap_blocks, fs->sb.s_zmap_blocks, storage);
    fs->zmap.data = storage;
    fs->zmap_data = storage;
    fs->zmap.length = MINIX_BLOCK_SIZE * fs->sb.s_zmap_blocks;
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
    curr_minix_fs = (minixfs_t) {
        .disk = disk
    };
    return EOK;
}

/**
 * Get current file system instance used by the system.
 */
minixfs_t* minixfs_get_current(void) {
    return &curr_minix_fs;
}

static errno_t bitmaps_init(minixfs_t* fs) {
    errno_t err = minix_sync_imap(fs);
    if (err != EOK) {
        return err;
    }
    err = minix_sync_zmap(fs);
    if (err != EOK) {
        return err;
    }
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

    err = bitmaps_init(fs);
    if (err != EOK) {
        return err;
    }
    return EOK;
}

static void indicate_successful_unmounting(minixfs_t* fs) {
    fs->sb.s_state = UNMOUNT_CLEAN;
    minix_write_block(fs, MINIXFS_SB_BLOCK, &fs->sb);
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

static errno_t setup_superblock(disk_t* disk, minix_superblock_t* sb) {
    int nzones = (disk_get_size(disk) / MINIX_BLOCK_SIZE);
    if (nzones - MINIXFS_DATA_ZONE_BLOCK <= 0) {
        dprintk("Disk not large enough for minixfs format");
        return EDISK;
    }
    *sb = (minix_superblock_t){
        .s_ninodes = MAX_INODES,
        .s_nzones = nzones,
        .s_imap_blocks = IMAP_BLOCKS,
        .s_zmap_blocks = ZMAP_BLOCKS,
        .s_firstdatazone = MINIXFS_DATA_ZONE_BLOCK,
        .s_magic = MINIX_MAGIC,
        .s_state = 1,
        .s_max_size = MINIX_BLOCK_SIZE * (INDIRECT_IDX + NINDIRECT_PTRS),
        .s_log_zone_size = 0
    };
    return EOK;
}

inline static int* create_nullspace(size_t size) {
    int* null_space = (int*)kmalloc(size);
    if (null_space == NULL) {
        return NULL;
    }
    for (unsigned i = 0; i < MINIX_BLOCK_SIZE / sizeof(int); ++i) {
        *(null_space + i) = 0;
    }
    return null_space;
}

inline static void set_root_imap_entry(minixfs_t* fs, int* null_space) {
    *null_space = 0x01; // LSb-first, setting superblock
    minix_write_nblocks(fs, MINIXFS_IMAP_BLOCK, IMAP_BLOCKS, null_space);
    *null_space = 0x00; // back to initial state
}

inline static void set_root_zmap_entry(minixfs_t* fs, int* null_space) {
    assert(MINIXFS_DATA_ZONE_BLOCK == 7 && "invalid data zone count");
    *null_space = 0xFF; // first 8 bits set
    minix_write_nblocks(fs, MINIXFS_ZMAP_BLOCK, ZMAP_BLOCKS, null_space);
    *null_space = 0x00; // back to initial state
}

inline static void populate_root_dir(minixfs_t* fs, void* null_space) {
    minix_dirent_t* root_dir_data = (minix_dirent_t*)null_space;
    *root_dir_data = (minix_dirent_t){
        .inode = 1,
        .name = {'.', '\0'}
    };
    root_dir_data++;
    *root_dir_data = (minix_dirent_t){
        .name = {'.', '.', '\0'},
        .inode = 1
    };
    root_dir_data--;
    minix_write_zone(fs, MINIXFS_DATA_ZONE_BLOCK, (void*)root_dir_data);
}

inline static void setup_root_inode(minix_inode_t* inode) {
    *inode = (minix_inode_t){
        .i_mode = MINIX_S_IFDIR | MINIX_S_IRWXU | MINIX_S_IRGRP | MINIX_S_IXGRP | MINIX_S_IRUSR | MINIX_S_IXUSR, // Dir | 755
        .i_nlinks = 2, // . and ..
        .i_size = 2 * sizeof(minix_dirent_t), // . and ..
        .i_zone = { MINIXFS_DATA_ZONE_BLOCK }
    };
}

static void write_root(minixfs_t* fs, int* null_space) {
    set_root_imap_entry(fs, null_space);
    set_root_zmap_entry(fs, null_space);

    minix_inode_t root_inode;
    setup_root_inode(&root_inode);
    *(minix_inode_t*)null_space = root_inode;
    minix_write_block(fs, MINIXFS_ITBL_BLOCK, null_space);

    populate_root_dir(fs, null_space);
}

inline static void disk_metadata_clear(minixfs_t* fs, int* null_space) {
    // sizeof(null_space) == MINIXFS_BLOCK_SIZE => must do iteratively
    for (uint32_t i = MINIXFS_IMAP_BLOCK; i < MINIXFS_DATA_ZONE_BLOCK; ++i) {
        minix_write_block(fs, i, null_space);
    }
}

/**
 * Format the given disk with a new MinixFS filesystem.
 *
 * This should write all the control blocks and fill the superblock with
 * appropriate values. After this call, the disk should be ready to be mounted
 * and used.
 */
errno_t minixfs_format(disk_t* disk) {
    minix_superblock_t sb;
    errno_t err = setup_superblock(disk, &sb);
    if (err != EOK) {
        return err;
    }
    minixfs_t mock_fs = mock_minixfs_create(disk);
    mock_fs.sb = sb;
    minix_write_block(&mock_fs, MINIXFS_SB_BLOCK, &sb);

    int* null_space = create_nullspace(MINIX_BLOCK_SIZE);
    if (null_space == NULL) {
        return ENOMEM;
    }
    disk_metadata_clear(&mock_fs, null_space);
    write_root(&mock_fs, null_space);
    kfree(null_space);
    // Leave data be (a sneaky backdoor for data extraction)
    return EOK;
}

static errno_t find_first_match(const char* name, void* dir_content, size_t content_size, uint16_t* result_ino) {
    minix_dirent_t* curr_entry = (minix_dirent_t*)dir_content;
    for (size_t i = 0; i < content_size / sizeof(minix_dirent_t); ++i) {
        if (strcmp(curr_entry->name, name, MINIX_NAME_LEN)) {
            *result_ino = curr_entry->inode;
            return EOK;
        }
        curr_entry++;
    }
    return ENOIND;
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
    minix_inode_t dir;
    errno_t err = minixfs_read_inode(fs, dir_ino, &dir);
    if (err != EOK) {
        return err;
    }
    if ((dir.i_mode & MINIX_S_IFDIR) == 0) {
        return ENODIR;
    }
    void* dir_content = kmalloc(MINIX_BLOCK_SIZE * (1 + (dir.i_size / MINIX_BLOCK_SIZE)));
    if (dir_content == NULL){
        return ENOMEM;
    }
    size_t bytes_read = 0;
    err = minixfs_read_file(fs, &dir, dir_content, 0, dir.i_size, &bytes_read);
    if (err != EOK) {
        kfree(dir_content);
        return err;
    }
    err = find_first_match(name, dir_content, dir.i_size, result_ino);
    kfree(dir_content);
    if (err != EOK) {
        return err;
    }
    return EOK;
}

/**
 * Read the inode with the given number from disk into the provided structure.
 */
errno_t minixfs_read_inode(minixfs_t* fs, uint16_t ino, minix_inode_t* inode) {
    if (!bitmap_is_set(&fs->imap, ino - 1) || ino > MAX_INODES || ino == 0) {
        return ENOIND;
    }
    // Assuming our formatting
    uint32_t itbl_start = MINIXFS_IMAP_BLOCK + fs->sb.s_imap_blocks + fs->sb.s_zmap_blocks;
    uint32_t itbl_size = calculate_itbl_size(fs->sb.s_ninodes);
    minix_inode_t* table_buffer = kmalloc(itbl_size * MINIX_BLOCK_SIZE);
    if (table_buffer == NULL) {
        return ENOMEM;
    }
    minix_read_nblocks(fs, itbl_start, itbl_size, table_buffer);
    table_buffer += (ino - 1); // Move to the respective inode entry
    *inode = *table_buffer;
    kfree(table_buffer);
    return EOK;
}

inline static void memcpy(void* dest, void* src, size_t n) {
    uint8_t* p = (uint8_t*)src;
    uint8_t* dest_byte = (uint8_t*)dest;
    for (size_t i = 0; i < n; ++i) {
        *dest_byte = *p;
        dest_byte++;
        p++;
    }
}

static errno_t fetch_zone_remainder(minixfs_t* fs, uint32_t zone, uint32_t from, uint32_t size, void** buffer, size_t* bytes_read) {
    if (size == 0) {
        return EOK;
    }
    panic_if(from + size > MINIX_BLOCK_SIZE, "zone remainder > zone size");
    uint32_t* cpy_buffer = kmalloc(size);
    if (cpy_buffer == NULL) {
        return ENOMEM;
    }
    minix_read_zone(fs, zone, cpy_buffer);
    void* cpy_buffer_shift = (void*)(cpy_buffer + from);
    memcpy(*buffer, cpy_buffer_shift, size);
    kfree(cpy_buffer);
    advance_buffer(buffer, size);
    *bytes_read += size;
    return EOK;
}

typedef struct {
    uint32_t zone_one; // first zone, including partially cut-off
    uint32_t nzones; // number of zones, including partially cut-off, non-including last remainder
    uint16_t zone_one_shift;
    uint16_t remainder_bytes;
} file_length_t;

static inline file_length_t analyze_file_length(uint32_t size, uint32_t offset) {
    return (file_length_t) {
        .zone_one = offset / MINIX_BLOCK_SIZE,
        .nzones = size / MINIX_BLOCK_SIZE,
        .zone_one_shift = offset % MINIX_BLOCK_SIZE,
        .remainder_bytes = (size - offset) % MINIX_BLOCK_SIZE
    };
}

static inline void file_length_reduce(file_length_t* file_length, uint32_t nzones) {
    if (nzones > file_length->nzones) {
        nzones = file_length->nzones;
        file_length->remainder_bytes = 0;
    }
    file_length->zone_one_shift = 0;
    file_length->nzones -= nzones;
}

static inline bool file_length_is_empty(file_length_t* file_length) {
    return file_length->nzones == 0 && file_length->remainder_bytes == 0;
}

static inline errno_t handle_zone_one_shift(minixfs_t* fs, uint16_t** ptrs, void** buffer,
        file_length_t* length, size_t* bytes_read) {
    if (length->zone_one_shift == 0) {
        return EOK;
    }
    errno_t err = fetch_zone_remainder(fs, **ptrs, length->zone_one_shift, MINIX_BLOCK_SIZE - length->zone_one_shift, buffer, bytes_read);
    if (err != EOK) {
        return err;
    }
    length->zone_one_shift = 0;
    length->nzones--;
    *ptrs = *ptrs + 1;
    return EOK;
}

/**
 * Follows a list of zone pointers and loads their contents to a buffer.
 *
 * @param fs: minix fs
 * @param ptrs: array of direct pointers
 * @param buffer: buffer to store to
 * @param length: file position state
 */
static errno_t follow_direct(minixfs_t* fs, uint16_t* ptrs, void** buffer,
        file_length_t length, size_t* bytes_read) {
    ptrs += length.zone_one;
    errno_t err = handle_zone_one_shift(fs, &ptrs, buffer, &length, bytes_read);
    if (err != EOK) {
        return err;
    }

    while (length.nzones > 0) {
        if ((*ptrs) == ZONE_UNALLOC) {
            return ENOENT;
        }
        minix_read_zone(fs, *ptrs, buffer);
        bytes_read += MINIX_BLOCK_SIZE;
        advance_buffer(buffer, MINIX_BLOCK_SIZE);
        length.nzones--;
        ptrs++;
    }
    return fetch_zone_remainder(fs, *ptrs, 0, length.remainder_bytes, buffer, bytes_read);
}

inline static errno_t handle_indirect_shift(minixfs_t* fs, uint16_t* ptrs, uint16_t* ptrs_buffer,
        void** buffer, file_length_t* length, size_t* bytes_read) {
    minix_read_zone(fs, *ptrs, (void*)ptrs_buffer);
    uint32_t direct_first_zone = length->zone_one % NINDIRECT_PTRS;
    uint32_t nzones_to_fetch = NINDIRECT_PTRS - direct_first_zone < length->nzones ? NINDIRECT_PTRS - direct_first_zone : length->nzones;
    length->nzones -= nzones_to_fetch;
    return follow_direct(
            fs,
            ptrs_buffer,
            buffer,
            (file_length_t) {
                    .zone_one = direct_first_zone,
                    .zone_one_shift = length->zone_one_shift,
                    .nzones = nzones_to_fetch,
                    .remainder_bytes = length->remainder_bytes },
            bytes_read);
}

static inline errno_t handle_indirect_remainder(minixfs_t* fs, uint16_t* ptrs, uint16_t* ptrs_buffer,
        void** buffer, file_length_t* length, size_t* bytes_read) {
    if (length->nzones == 0) {
        return EOK;
    }
    minix_read_zone(fs, *ptrs, (void*)ptrs_buffer);
    return follow_direct(
            fs,
            ptrs_buffer,
            buffer,
            (file_length_t) {
                    .zone_one = 0,
                    .nzones = length->nzones,
                    .remainder_bytes = length->remainder_bytes,
                    .zone_one_shift = 0 },
            bytes_read);
}

static errno_t follow_indirect_block(minixfs_t* fs, uint16_t* ptrs, void** data_buffer,
        file_length_t length, size_t* bytes_read) {
    ptrs += (length.zone_one / NINDIRECT_PTRS);
    /* Allocation happens now because premature allocation might not be needed */
    uint16_t* pointer_buffer = (uint16_t*)kmalloc(MINIX_BLOCK_SIZE);
    if (pointer_buffer == NULL) {
        return ENOMEM;
    }
    errno_t err = handle_indirect_shift(fs, ptrs, pointer_buffer, data_buffer, &length, bytes_read);
    if (err != EOK) {
        kfree(pointer_buffer);
        return err;
    }
    ptrs++;
    while (length.nzones > NINDIRECT_PTRS) {
        minix_read_block(fs, *ptrs, (void*)pointer_buffer);
        errno_t err = follow_direct(
                fs,
                pointer_buffer,
                data_buffer,
                (file_length_t) {
                        .zone_one = 0,
                        .nzones = NINDIRECT_PTRS,
                        .zone_one_shift = 0,
                        .remainder_bytes = 0 },
                bytes_read);
        if (err != EOK) {
            kfree(pointer_buffer);
            return err;
        }
        length.nzones -= NINDIRECT_PTRS;
        ptrs++;
    }
    err = handle_indirect_remainder(fs, ptrs, pointer_buffer, data_buffer, &length, bytes_read);
    if (err != EOK) {
        return err;
    }

    kfree(pointer_buffer);
    return err;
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
    if (fs == NULL || inode == NULL || buffer == NULL) {
        return EINVAL;
    }
    if (offset + size > inode->i_size) {
        return EINVAL;
    }
    file_length_t file_length = analyze_file_length(size, offset);
    dprintk("\nZone one: %d\nNZones: %d\nRemainder: %d\n\n", file_length.zone_one, file_length.nzones, file_length.remainder_bytes);
    // inode->i_zone[0..6] (direct zones)
    if (file_length.zone_one < INDIRECT_IDX) {
        errno_t err = follow_direct(
                fs,
                inode->i_zone,
                &buffer,
                (file_length_t) {
                        .zone_one = file_length.zone_one,
                        .nzones = INDIRECT_IDX - file_length.zone_one <= file_length.nzones ? INDIRECT_IDX - file_length.zone_one : file_length.nzones,
                        .remainder_bytes = INDIRECT_IDX - file_length.zone_one <= file_length.nzones ? 0 : file_length.remainder_bytes,
                        .zone_one_shift = file_length.zone_one_shift },
                bytes_read);
        if (err != EOK) {
            return err;
        }
        file_length_reduce(&file_length, INDIRECT_IDX - file_length.zone_one);
    }
    if (file_length_is_empty(&file_length)) {
        return EOK;
    }

    // inode->i_zone[7] (indirect zone)
    // expecting to end here
    if (file_length.zone_one < NINDIRECT_PTRS) {
        errno_t err = follow_indirect_block(
                fs,
                &inode->i_zone[INDIRECT_IDX],
                &buffer,
                (file_length_t) {
                        .zone_one = file_length.zone_one - INDIRECT_IDX > 0 ? file_length.zone_one - INDIRECT_IDX : 0,
                        .nzones = file_length.nzones,
                        .remainder_bytes = file_length.remainder_bytes,
                        .zone_one_shift = file_length.zone_one_shift },
                bytes_read);
        if (err != EOK) {
            return err;
        }
        file_length_reduce(&file_length, NINDIRECT_PTRS);
    }
    if (file_length_is_empty(&file_length)) {
        return EOK;
    }

    panic("double indirect not implemented");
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
    if (ino == 0 || ino > MAX_INODES) {
        return EINVAL;
    }
    // Expecting the caller knows about potential overwriting
    uint32_t itbl_size = calculate_itbl_size(fs->sb.s_ninodes);
    minix_inode_t* itbl_buffer = kmalloc(MINIX_BLOCK_SIZE * itbl_size);
    if (itbl_buffer == NULL) {
        return ENOMEM;
    }
    minix_set_imap(fs, ino);
    minix_fill_itbl(fs, ino, inode, itbl_buffer);
    kfree(itbl_buffer);
    return EOK;
}

static errno_t find_free_inode(minixfs_t* fs, uint16_t* new_ino) {
    size_t new = 0;
    errno_t err = bitmap_find_range(&fs->imap, 1, false, &new);
    if (err != EOK) {
        dprintk("maximum amount of inodes reached, cannot allocate");
        return err;
    }
    *new_ino = new + 1;
    return EOK;
}

static errno_t dir_add_zone(minixfs_t* fs, minix_inode_t* dir, uint16_t ino) {
    size_t new = 0;
    errno_t err = bitmap_find_range(&fs->zmap, 1, false, &new);
    if (err != EOK) {
        dprintk("no zones left");
        return err;
    }
    
    dir->i_size += sizeof(minix_dirent_t);
    return EOK;
}

static errno_t append_dir_entry(minixfs_t* fs, minix_inode_t* dir, uint16_t dir_ino,
    uint16_t ino, const char* name) {
    if (dir->i_size % MINIX_BLOCK_SIZE == 0) {
        dir_add_zone(fs, dir, dir_ino);
    }
    return EOK;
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
    panic_if(fs == NULL || fs ->disk == NULL || new_ino == NULL || name == NULL, "unexpected NULL when creating file");
    if (strlen(name) > MINIX_NAME_LEN) {
        dprintk("name too long");
        return EINVAL;
    }
    minix_inode_t dir_inode;
    minixfs_read_inode(fs, dir_ino, &dir_inode);
    if (!MINIX_ISDIR(dir_inode.i_mode)) {
        dprintk("provided inode is not a directory");
        return EINVAL;
    }
    errno_t err = find_free_inode(fs, new_ino);
    if (err != EOK) {
        return err;
    }
    minix_inode_t inode = (minix_inode_t) {
        .i_mode = mode,
        .i_size = 0,
        .i_nlinks = 0,
    };
    err = minixfs_write_inode(fs, *new_ino, &inode);
    if (err != EOK) {
        return err;
    }

    err = append_dir_entry(fs, &dir_inode, dir_ino, *new_ino, name);
    if (err != EOK) {
        return err;
    }
    return EOK;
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
