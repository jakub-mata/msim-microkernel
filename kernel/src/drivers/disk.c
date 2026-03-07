// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/disk.h>
#include <errno.h>
#include <lib/print.h>
#include <mm/as.h>
#include <proc/mutex.h>
#include <proc/thread.h>

typedef enum {
    NONE,
    READ,
    WRITE
} operation_t;

typedef struct {
    thread_t* waiting_thread;
    operation_t type;
    uint32_t sector;
    void* buffer;
} current_operation_t;

static current_operation_t curr_op; 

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
    curr_op = (current_operation_t) {
        .waiting_thread = NULL,
        .type = NONE
    };
    mutex_init(&disk_m);
}

/**
 * Get the disk currently being used by the system.
 */
disk_t* disk_get_current(void) {
    return &current_disk;
}

static uint64_t combine_address(uint32_t hi, uint32_t lo) {
    return ((uint64_t)hi << 32) | (uint64_t)lo;
}

/**
 * Get the size of the disk in bytes.
 */
uint64_t disk_get_size(disk_t* disk) {
    return combine_address(
            disk->registers->disk_size_hi,
            disk->registers->disk_size_lo);
}

static inline bool is_disk_invalid(disk_t* disk) {
    return disk == NULL || disk->registers == NULL;
}

static inline void set_registers_read(disk_registers_t* registers, uint32_t sector, void* buffer) {
    assert(registers != NULL);
    registers->dma_addr_lo = (uint32_t)buffer;
    registers->sector = sector;
    /* this also sets reserved values to zero, which we probably should not do */
    #ifdef DISK_POLLING
    registers->status_command.command = READ_FLAG | INTERRUPT_DEASSERTED
    #else
    registers->status_command.command = READ_FLAG & (!INTERRUPT_DEASSERTED);
    #endif
}

static inline void set_registers_write(disk_registers_t* registers, uint32_t sector, const void* buffer) {
    assert(registers != NULL);
    registers->dma_addr_lo = (uint32_t)buffer;
    registers->sector = sector;
    /* this also sets reserved values to zero, which we probably should not do */
    #ifdef DISK_POLLING
    registers->status_command.command = READ_FLAG | INTERRUPT_DEASSERTED
    #else
    registers->status_command.command = READ_FLAG & (!INTERRUPT_DEASSERTED);
    #endif
}


static inline void __attribute__((deprecated)) poll_device(disk_registers_t* registers) {
    while ((registers->status_command.status & BUSY_FLAG) != 0) {
        // POLLING
    }
}

static inline void wait_for_intr() {
    thread_suspend();
}

static inline errno_t check_cmd_result(uint32_t status) {
#ifdef DISK_POLLING
    if ((status & BUSY_FLAG) != 0) {
        return EBUSY;
    }
#endif
    if ((status & ERROR_FLAG) != 0) {
        return EDISK;
    }
    return EOK;
}

static errno_t perform_read_sector(disk_registers_t* registers, uint32_t sector, void* buffer) {
    set_registers_read(registers, sector, buffer);
#ifdef DISK_POLLING
    poll_device(registers);
#else
    wait_for_intr();
#endif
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
    errno_t err = perform_read_sector(disk->registers, sector, buffer);
    mutex_unlock(&disk_m);
    return err;
}

static inline errno_t perform_write_sector(disk_registers_t* registers, uint32_t sector, const void* buffer) {
    set_registers_write(registers, sector, buffer);
#ifdef DISK_POLLING
    poll_device(registers);
#else
    wait_for_intr();
#endif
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
    errno_t err = perform_write_sector(disk->registers, sector, buffer);
    mutex_unlock(&disk_m);
    return err;
}

/** Handle disk interrupt after completed read / write.
 * 
 * @param disk Disk who caused the interrupt
 */
void disk_handle_interrupt(disk_t* disk) {
    assert(curr_op.waiting_thread != NULL && "Disk interrupt without a waiting thread");
    assert((disk->registers->status_command.status & INTERRUPT_PENDING_FLAG) == 0 && "No pending interrupt in disk interrupt handler");
    disk->registers->status_command.status &= !(INTERRUPT_PENDING_FLAG);
    thread_wakeup(curr_op.waiting_thread);
}
