// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <errno.h>

/** Initialize the disk driver.
 *
 * Called once at system boot.
 */
void disk_init() {
}

/**
 * Get the disk currently being used by the system.
 */
disk_t* disk_get_current(void) {
    return NULL;
}

/**
 * Get the size of the disk in bytes.
 */
uint64_t disk_get_size(disk_t* disk) {
    return 0;
}

/** Read a sector from the disk into the provided buffer.
 *
 * This function should block until the read operation is complete. The buffer
 * must be at least DISK_SECTOR_SIZE bytes long.
 *
 * @param disk Disk to read from.
 * @param sector Sector number to read.
 * @param buffer Buffer to read the data into.
 * @return Error code.
 */
errno_t disk_read_sector(disk_t* disk, uint32_t sector, void* buffer) {
    return ENOIMPL;
}

/** Write a sector to the disk from the provided buffer.
 *
 * This function should block until the write operation is complete. The buffer
 * must be at least DISK_SECTOR_SIZE bytes long.
 *
 * @param disk Disk to write to.
 * @param sector Sector number to write.
 * @param buffer Buffer containing the data to write.
 * @return Error code.
 */
errno_t disk_write_sector(disk_t* disk, uint32_t sector, const void* buffer) {
    return ENOIMPL;
}
