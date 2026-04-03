#include <drivers/disk.h>
#include <errno.h>
#include <fs/minix.h>
#include <fs/minix-persist.h>
#include <lib/string.h>
#include <mm/heap.h>


void minix_read_block(disk_t* disk, uint32_t block, void* block_buffer) {
    uintptr_t storage_cp = (uintptr_t)block_buffer;
    uint32_t first_sector = block * SECTORS_PER_BLOCK;

    disk_read_sector(disk, first_sector, (void*)storage_cp);
    storage_cp += DISK_SECTOR_SIZE;
    first_sector++;
    disk_read_sector(disk, first_sector, (void*)storage_cp);
}

void minix_read_nblocks(disk_t* disk, uint32_t first_block, size_t n, void* blocks_buffer) {
    uintptr_t storage_cp = (uintptr_t)blocks_buffer;

    for (size_t i = 0; i < n; ++i) {
        minix_read_block(disk, first_block, (void*)storage_cp);
        first_block++;
        storage_cp += MINIX_BLOCK_SIZE;
    }
}

void minix_write_block(disk_t* disk, uint32_t block, const void* block_buffer) {
    uint32_t sector = block * SECTORS_PER_BLOCK;

    disk_write_sector(disk, sector, block_buffer);
    const void* storage_pp = (const void*)((uintptr_t)block_buffer + DISK_SECTOR_SIZE);
    sector++;
    disk_write_sector(disk, sector, storage_pp);
}

void minix_write_nblocks(disk_t* disk, uint32_t first_block, size_t n, const void* blocks_buffer) {
    for (size_t i = 0; i < n; ++i) {
        const void* storage_pp = (const void*)((uintptr_t)blocks_buffer + n * MINIX_BLOCK_SIZE);
        minix_write_block(disk, first_block, storage_pp);
        first_block++;
    }
}

void minix_set_imap(minixfs_t* fs, uint16_t ino) {
    panic_if(ino > MAX_INODES || ino == 0, "invalid ino number");
    minix_read_nblocks(fs->disk, MINIXFS_IMAP_BLOCK, IMAP_BLOCKS, fs->imap.data);
    bitmap_set(&fs->imap, ino - 1, true);
    minix_write_nblocks(fs->disk, MINIXFS_IMAP_BLOCK, IMAP_BLOCKS, fs->imap.data);
}

void minix_set_zmap(minixfs_t* fs, uint16_t zone) {
    minix_read_nblocks(fs->disk, MINIXFS_ZMAP_BLOCK, ZMAP_BLOCKS, fs->zmap.data);
    bitmap_set(&fs->imap, zone - 1, true);
    minix_write_nblocks(fs->disk, MINIXFS_ZMAP_BLOCK, ZMAP_BLOCKS, fs->zmap.data);
}

void minix_fill_itbl(minixfs_t* fs, uint16_t ino, const minix_inode_t* inode, minix_inode_t* itbl_buffer) {
    minix_read_nblocks(fs->disk, MINIXFS_ITBL_BLOCK, ITBL_BLOCKS, itbl_buffer);
    itbl_buffer += ino - 1;
    *itbl_buffer = *inode; 
    minix_write_nblocks(fs->disk, MINIXFS_ITBL_BLOCK, ITBL_BLOCKS, itbl_buffer);
}

void minix_read_zone(disk_t* disk, uint16_t zone, void* zone_buffer) {
    minix_read_block(disk, zone, zone_buffer);
}

void minix_write_zone(disk_t* disk, uint16_t zone, const void* zone_buffer) {
    minix_write_block(disk, zone, zone_buffer);
}
