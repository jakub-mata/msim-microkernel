#include <drivers/disk.h>
#include <errno.h>
#include <fs/minix-persist.h>
#include <fs/minix.h>
#include <lib/string.h>
#include <mm/heap.h>

inline static uint32_t calculate_itbl_block(minix_superblock_t* sb, uint16_t ino) {
    uint32_t itbl_start = MINIXFS_IMAP_BLOCK + sb->s_imap_blocks + sb->s_zmap_blocks;
    uint32_t block_offset = (ino - 1) / MINIX_BLOCK_SIZE / sizeof(minix_inode_t);
    return itbl_start + block_offset;
}

void minix_read_block(minixfs_t* fs, uint32_t block, void* block_buffer) {
    uintptr_t storage_cp = (uintptr_t)block_buffer;
    uint32_t first_sector = block * SECTORS_PER_BLOCK;

    disk_read_sector(fs->disk, first_sector, (void*)storage_cp);
    storage_cp += DISK_SECTOR_SIZE;
    first_sector++;
    disk_read_sector(fs->disk, first_sector, (void*)storage_cp);
}

void minix_read_nblocks(minixfs_t* fs, uint32_t first_block, size_t n, void* blocks_buffer) {
    uintptr_t storage_cp = (uintptr_t)blocks_buffer;

    for (size_t i = 0; i < n; ++i) {
        minix_read_block(fs, first_block, (void*)storage_cp);
        first_block++;
        storage_cp += MINIX_BLOCK_SIZE;
    }
}

void minix_write_block(minixfs_t* fs, uint32_t block, const void* block_buffer) {
    uint32_t sector = block * SECTORS_PER_BLOCK;
    disk_write_sector(fs->disk, sector, block_buffer);
    const void* storage_pp = (const void*)((uintptr_t)block_buffer + DISK_SECTOR_SIZE);
    sector++;
    disk_write_sector(fs->disk, sector, storage_pp);
}

void minix_write_nblocks(minixfs_t* fs, uint32_t first_block, size_t n, const void* blocks_buffer) {
    for (size_t i = 0; i < n; ++i) {
        const void* storage_pp = (const void*)((uintptr_t)blocks_buffer + i * MINIX_BLOCK_SIZE);
        minix_write_block(fs, first_block, storage_pp);
        first_block++;
    }
}

void minix_set_imap(minixfs_t* fs, uint16_t ino) {
    panic_if(ino > fs->sb.s_ninodes || ino == 0, "invalid ino number");
    minix_read_nblocks(fs, MINIXFS_IMAP_BLOCK, fs->sb.s_imap_blocks, fs->imap.data);
    bitmap_set(&fs->imap, ino - 1, true);
    minix_write_nblocks(fs, MINIXFS_IMAP_BLOCK, fs->sb.s_imap_blocks, fs->imap.data);
}

void minix_set_zmap(minixfs_t* fs, uint16_t zone) {
    uint32_t zmap_start = MINIXFS_IMAP_BLOCK + fs->sb.s_imap_blocks;
    minix_read_nblocks(fs, zmap_start, fs->sb.s_zmap_blocks, fs->zmap.data);
    bitmap_set(&fs->zmap, zone, true);
    minix_write_nblocks(fs, zmap_start, fs->sb.s_zmap_blocks, fs->zmap.data);
}

void minix_fill_itbl(minixfs_t* fs, uint16_t ino, const minix_inode_t* inode, minix_inode_t* itbl_buffer) {
    uint32_t itbl_block = calculate_itbl_block(&fs->sb, ino);
    minix_read_block(fs, itbl_block, itbl_buffer);
    minix_inode_t* entry_p = itbl_buffer + (ino - 1) % (MINIX_BLOCK_SIZE / sizeof(minix_inode_t));
    *entry_p = *inode;
    minix_write_block(fs, itbl_block, itbl_buffer);
}

void minix_read_itbl_entry(minixfs_t* fs, uint16_t ino, minix_inode_t* inode, minix_inode_t* itbl_buffer) {
    uint32_t itbl_block = calculate_itbl_block(&fs->sb, ino);
    minix_read_block(fs, itbl_block, itbl_buffer);
    minix_inode_t* entry_p = itbl_buffer + (ino - 1) % (MINIX_BLOCK_SIZE / sizeof(minix_inode_t));
    *inode = *entry_p;
}

void minix_read_zone(minixfs_t* fs, uint16_t zone, void* zone_buffer) {
    minix_read_block(fs, zone, zone_buffer);
}

void minix_write_zone(minixfs_t* fs, uint16_t zone, const void* zone_buffer) {
    minix_write_block(fs, zone, zone_buffer);
}
