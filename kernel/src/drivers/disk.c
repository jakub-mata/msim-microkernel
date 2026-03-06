// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <errno.h>
#include <mm/as.h>
#include <proc/mutex.h>

static mutex_t disk_m;

static disk_t current_disk = {
    .registers = NULL
};

/** Initialize the disk driver.
 *
 * Called once at system boot.
 */
void disk_init() {
    current_disk.registers = (disk_registers_t*)DISK_ADDRESS;
    mutex_init(&disk_m);
}

/**
 * Get the disk currently being used by the system.
 */
disk_t* disk_get_current(void) {
    return &current_disk;
}

static uint64_t combine_address(uint32_t high, uint64_t lo) {
    return ((uint64_t)high << 32) | (uint64_t)lo;
}

/**
 * Get the size of the disk in bytes.
 */
uint64_t disk_get_size(disk_t* disk) {
    return combine_address(
        disk->registers->disk_size_hi,
        disk->registers->disk_size_lo
    );
}

static inline bool is_disk_invalid(disk_t* disk) {
    return disk == NULL || disk->registers == NULL;
}

static inline void set_registers_read(disk_registers_t* registers, uint32_t sector, void* buffer) {
    assert(registers != NULL);
    registers->dma_addr_lo = (uint32_t)buffer; // registers->dma_addr_hi need not
    registers->sector = sector;
    registers->status_command.command = READ_FLAG; /* deassert WRITE_FLAG and 
    INTERRUPT_DEASSERT - this also sets reserved values to zero, which we
    probably should not do */
}

static inline void set_registers_write(disk_registers_t* registers, uint32_t sector, const void* buffer) {
    assert(registers != NULL);
    registers->dma_addr_lo = (uint32_t)buffer; // registers->dma_addr_hi need not
    registers->sector = sector;
    registers->status_command.command = WRITE_FLAG; /* deassert READ_FLAG and 
    INTERRUPT_DEASSERT - this also sets reserved values to zero, which we
    probably should not do */
}

static inline void poll_device(uint32_t status) {
    while ((status & BUSY_FLAG) != 0) {
        // POLLING
    }
}

static inline errno_t check_cmd_result(uint32_t status) {
    if ((status & BUSY_FLAG) != 0) {
        return EBUSY;
    }
    if ((status & ERROR_FLAG) != 0) {
        return EDISK;
    }
    return EOK;
}

static errno_t perform_read_sector(disk_registers_t* registers, uint32_t sector, void* buffer) {
    set_registers_read(registers, sector, buffer);
    poll_device(registers->status_command.status);
    return check_cmd_result(registers->status_command.status);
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
    if (is_disk_invalid(disk)) {
        return EINVAL;
    }
    mutex_lock(&disk_m);
    bool err = perform_read_sector(disk->registers, sector, buffer);
    mutex_unlock(&disk_m);
    return err;
}

static inline errno_t perform_write_sector(disk_registers_t* registers, uint32_t sector, const void* buffer) {
    set_registers_write(registers, sector, buffer);
    poll_device(registers->status_command.status);
    return check_cmd_result(registers->status_command.status);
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
    if (is_disk_invalid(disk)) {
        return EINVAL;
    }
    mutex_lock(&disk_m);
    bool err = perform_write_sector(disk->registers, sector, buffer);
    mutex_unlock(&disk_m);
    return err;
}
