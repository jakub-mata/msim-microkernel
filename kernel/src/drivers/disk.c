// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <drivers/csr.h>
#include <drivers/disk.h>
#include <errno.h>
#include <exc.h>
#include <lib/print.h>
#include <mm/as.h>
#include <proc/mutex.h>
#include <proc/sem.h>
#include <proc/thread.h>

// #define DISK_POLLING

typedef enum {
    READ,
    WRITE
} operation_t;

typedef struct {
    operation_t type;
    uint32_t sector;
    const void* buffer;
} current_operation_t;

static current_operation_t curr_op;

static sem_t disk_intr_sem;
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
    sem_init(&disk_intr_sem, 0);
    mutex_init(&disk_m);
    csr_set(sie, CSR_SIE_SEIE);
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
    registers->status_command.command = READ_FLAG | INTERRUPT_DEASSERTED;
}

static inline void set_registers_write(disk_registers_t* registers, uint32_t sector, const void* buffer) {
    assert(registers != NULL);
    registers->dma_addr_lo = (uint32_t)buffer;
    registers->sector = sector;
    /* this also sets reserved values to zero, which we probably should not do */
    registers->status_command.command = WRITE_FLAG | INTERRUPT_DEASSERTED;
}

static inline void poll_device(disk_registers_t* registers) {
    while ((registers->status_command.status & BUSY_FLAG) != 0) {
        // POLLING
    }
}

static inline void prepare_for_intr(operation_t type, uint32_t sector, const void* buffer) {
    curr_op.type = type;
    curr_op.sector = sector;
    curr_op.buffer = buffer;
}

static inline void wait_for_intr() {
    sem_wait(&disk_intr_sem);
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
    prepare_for_intr(READ, sector, buffer);
    bool sip = interrupts_disable();
    set_registers_read(registers, sector, buffer);
    wait_for_intr();
    interrupts_restore(sip);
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
    prepare_for_intr(WRITE, sector, buffer);
    set_registers_write(registers, sector, buffer);
    wait_for_intr();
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
    assert((disk->registers->status_command.status & INTERRUPT_PENDING_FLAG) != 0 && "No pending interrupt in disk interrupt handler");
    disk->registers->status_command.command = INTERRUPT_DEASSERTED;
    sem_post(&disk_intr_sem);
}
