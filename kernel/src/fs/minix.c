// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <fs/minix.h>

/**
 * Initialize the MinixFS filesystem on top of a disk.
 *
 * Called once at system boot. The function is expected to cache information
 * from the superblock etc. (the function shall not modify the filesystem
 * in any way).
 */
errno_t minixfs_init(disk_t* disk) {
    return ENOIMPL;
}

/**
 * Get current file system instance used by the system.
 */
minixfs_t* minixfs_get_current(void) {
    return NULL;
}

/**
 * Mount an existing MinixFS filesystem from disk.
 */
errno_t minixfs_mount(minixfs_t* fs) {
    return ENOIMPL;
}

/**
 * Unmount the MinixFS filesystem and release any associated resources.
 */
void minixfs_unmount(minixfs_t* fs) {
}

/**
 * Format the given disk with a new MinixFS filesystem.
 *
 * This should write all the control blocks and fill the superblock with
 * appropriate values. After this call, the disk should be ready to be mounted
 * and used.
 */
errno_t minixfs_format(disk_t* disk) {
    return ENOIMPL;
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
