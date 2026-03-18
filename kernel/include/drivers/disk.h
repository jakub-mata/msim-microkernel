// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#ifndef _DRIVERS_DISK_H
#define _DRIVERS_DISK_H

#include <errno.h>
#include <types.h>

/** Sector size is hard-coded by MSIM. */
#define DISK_SECTOR_SIZE 512

/** Disk registers virtual address (map 1:1). */
#define DISK_ADDRESS 0x90001000

/** Status register position maps */
#define BUSY_FLAG 0x10
#define ERROR_FLAG 0x08
#define INTERRUPT_PENDING_FLAG 0x04

/** Command register position maps */
#define INTERRUPT_DEASSERTED 0x04
#define READ_FLAG 0x01
#define WRITE_FLAG 0x02

typedef union {
    volatile uint32_t status;
    volatile uint32_t command;
} status_command_t;

/**
 * This structure represents the memory-mapped registers of the disk controller.
 *
 * For more information, please refer to the MSIM `ddisk` device documentation.
 *
 * https://msim.readthedocs.io/en/latest/reference/devices.html#block-device-ddisk
 */
typedef struct {
    volatile uint32_t dma_addr_lo;
    volatile uint32_t sector;
    volatile status_command_t status_command;
    volatile uint32_t disk_size_lo;
    volatile uint32_t dma_addr_hi;
    volatile uint32_t reserved;
    volatile uint32_t disk_size_hi;
} disk_registers_t;

/** Information about a disk. */
typedef struct {
    disk_registers_t* registers;
} disk_t;

void disk_init(void);

disk_t* disk_get_current(void);
uint64_t disk_get_size(disk_t* disk);

errno_t disk_read_sector(disk_t* disk, uint32_t sector, void* buffer);
errno_t disk_write_sector(disk_t* disk, uint32_t sector, const void* buffer);

void disk_handle_interrupt(disk_t* disk);

#endif
