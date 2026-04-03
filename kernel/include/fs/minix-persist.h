#ifndef _MINIX_PERSIST_H
#define _MINIX_PERSIST_H

#include <fs/minix.h>

/**
 * Constants for formatting
 */
#define IMAP_BLOCKS 1
#define ZMAP_BLOCKS 2
#define ITBL_BLOCKS 2
#define MAX_INODES 64

/**
 * 1st block (Sector 0 and 1) ==> Bootloader
 * 2nd block (Sector 2 and 3) ==> Superblock
 * 3rd block (Sector 4 and 5...) ==> IMAP
 */
#define SECTORS_PER_BLOCK (MINIX_BLOCK_SIZE / DISK_SECTOR_SIZE)
#define MINIXFS_SB_BLOCK 1
#define MINIXFS_IMAP_BLOCK 2
#define MINIXFS_ZMAP_BLOCK (MINIXFS_IMAP_BLOCK + IMAP_BLOCKS)
#define MINIXFS_ITBL_BLOCK (MINIXFS_ZMAP_BLOCK + ZMAP_BLOCKS)
#define MINIXFS_DATA_ZONE_BLOCK (MINIXFS_ITBL_BLOCK + ITBL_BLOCKS)

/**
 * All provided buffers are expected to be large enough to match the given size.
 */
void minix_read_block(minixfs_t* fs, uint32_t block, void* block_buffer);
void minix_read_nblocks(minixfs_t* fs, uint32_t first_block, size_t n, void* blocks_buffer);
void minix_write_block(minixfs_t* fs, uint32_t block, const void* block_buffer);
void minix_write_nblocks(minixfs_t* fs, uint32_t first_block, size_t n, const void* blocks_buffer);

/**
 * Bitmap storage is supposed to be large enough for IMAP / ZMAP blocks
 */
void minix_set_imap(minixfs_t* fs, uint16_t ino);
void minix_set_zmap(minixfs_t* fs, uint16_t zone);
void minix_fill_itbl(minixfs_t* fs, uint16_t ino, const minix_inode_t* inode, minix_inode_t* itbl_buffer);
void minix_read_itbl_entry(minixfs_t* fs, uint16_t ino, minix_inode_t* inode, minix_inode_t* itbl_buffer);

void minix_read_zone(minixfs_t* fs, uint16_t zone, void* zone_buffer);
void minix_write_zone(minixfs_t* fs, uint16_t zone, const void* zone_buffer);

#endif // _MINIX_PERSIST_H