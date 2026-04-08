#!/usr/bin/env python3
"""
Create a MinixFS v1 disk image from a directory.
Currently, this utility does NOT support double indirect blocks.

Usage: ./mkminixfs.py <source_directory> <output_image>
"""

import os
import sys
import time
from ctypes import Structure, addressof, c_uint8, c_uint16, c_uint32, sizeof, string_at
from pathlib import Path

# MinixFS v1 constants
MINIX_MAGIC = 0x137F
DISK_SECTOR_SIZE = 512
MINIX_BLOCK_SIZE = 2 * DISK_SECTOR_SIZE
MINIX_NAME_LEN = 14
MINIX_ROOT_INO = 1

# File mode bits
MINIX_S_IFMT = 0o170000
MINIX_S_IFREG = 0o100000
MINIX_S_IFDIR = 0o040000

# Filesystem parameters
NINODES = 360
NZONES = 4096
IMAP_BLOCKS = 1
ZMAP_BLOCKS = 1
INODE_TABLE_BLOCKS = 23  # 360 inodes / (1024 / 32) = 23 blocks
FIRST_DATA_ZONE = 2 + IMAP_BLOCKS + ZMAP_BLOCKS + INODE_TABLE_BLOCKS  # 27


class MinixSuperblock(Structure):
    """MinixFS v1 superblock"""

    _pack_ = 1
    _fields_ = [
        ("s_ninodes", c_uint16),
        ("s_nzones", c_uint16),
        ("s_imap_blocks", c_uint16),
        ("s_zmap_blocks", c_uint16),
        ("s_firstdatazone", c_uint16),
        ("s_log_zone_size", c_uint16),
        ("s_max_size", c_uint32),
        ("s_magic", c_uint16),
        ("s_state", c_uint16),
    ]

    def __init__(self):
        super().__init__()
        self.s_ninodes = NINODES
        self.s_nzones = NZONES
        self.s_imap_blocks = IMAP_BLOCKS
        self.s_zmap_blocks = ZMAP_BLOCKS
        self.s_firstdatazone = FIRST_DATA_ZONE
        self.s_log_zone_size = 0
        self.s_max_size = 64 * 1024 * 1024
        self.s_magic = MINIX_MAGIC
        self.s_state = 1


class MinixInode(Structure):
    """MinixFS v1 inode"""

    _pack_ = 1
    _fields_ = [
        ("i_mode", c_uint16),
        ("i_uid", c_uint16),
        ("i_size", c_uint32),
        ("i_time", c_uint32),
        ("i_gid", c_uint8),
        ("i_nlinks", c_uint8),
        ("i_zone", c_uint16 * 9),
    ]

    def __init__(self, mode=0, uid=0, size=0, gid=0, nlinks=0):
        super().__init__()
        self.i_mode = mode
        self.i_uid = uid
        self.i_size = size
        self.i_time = int(time.time())
        self.i_gid = gid
        self.i_nlinks = nlinks
        for i in range(9):
            self.i_zone[i] = 0


class MinixDirent(Structure):
    """MinixFS v1 directory entry"""

    _pack_ = 1
    _fields_ = [
        ("inode", c_uint16),
        ("name", c_uint8 * MINIX_NAME_LEN),
    ]

    def __init__(self, inode=0, name=""):
        super().__init__()
        self.inode = inode
        name_bytes = name.encode("ascii")[:MINIX_NAME_LEN]
        for i in range(MINIX_NAME_LEN):
            self.name[i] = name_bytes[i] if i < len(name_bytes) else 0


def struct_to_bytes(struct):
    """Convert a ctypes Structure to bytes"""
    return string_at(addressof(struct), sizeof(struct))


class MinixFS:
    """MinixFS v1 filesystem builder"""

    def __init__(self):
        # Create empty disk image
        self.disk = bytearray(NZONES * MINIX_BLOCK_SIZE)

        # Bitmaps
        self.imap = bytearray(IMAP_BLOCKS * MINIX_BLOCK_SIZE)
        self.zmap = bytearray(ZMAP_BLOCKS * MINIX_BLOCK_SIZE)

        # Inode table
        self.inodes = [MinixInode() for _ in range(NINODES)]

        # Next available inode/zone
        self.next_inode = 2  # 0 is invalid, 1 is root
        self.next_zone = FIRST_DATA_ZONE + 1  # First zone after root's data

        # Mark reserved resources
        self._mark_inode_used(
            0
        )  # bit 0 always set (phantom inode 0, standard Minix convention)
        self._mark_inode_used(1)  # inode 1 (root) pre-allocated

        for zone in range(
            FIRST_DATA_ZONE + 1
        ):  # mark zones 0-27 (metadata + root data)
            self._mark_zone_used(zone)

    def _mark_inode_used(self, ino):
        """Mark an inode as used in the bitmap (bit N = inode N, bit 0 = phantom)"""
        byte_idx = ino // 8
        bit_idx = ino % 8
        self.imap[byte_idx] |= 1 << bit_idx

    def _mark_zone_used(self, zone):
        """Mark a zone as used in the bitmap (bit N = zone N, absolute)"""
        byte_idx = zone // 8
        bit_idx = zone % 8
        self.zmap[byte_idx] |= 1 << bit_idx

    def _alloc_inode(self):
        """Allocate a new inode"""
        if self.next_inode >= NINODES:
            raise RuntimeError("Out of inodes")
        ino = self.next_inode
        self.next_inode += 1
        self._mark_inode_used(ino)
        return ino

    def _alloc_zone(self):
        """Allocate a new data zone"""
        if self.next_zone >= NZONES:
            raise RuntimeError("Out of zones")
        zone = self.next_zone
        self.next_zone += 1
        self._mark_zone_used(zone)
        return zone

    def _write_block(self, block_num, data):
        """Write data to a block"""
        offset = block_num * MINIX_BLOCK_SIZE
        if isinstance(data, (bytes, bytearray)):
            data_bytes = bytes(data)
        else:
            data_bytes = bytes(data)

        # Pad to block size if needed
        if len(data_bytes) < MINIX_BLOCK_SIZE:
            data_bytes += b"\x00" * (MINIX_BLOCK_SIZE - len(data_bytes))
        self.disk[offset : offset + MINIX_BLOCK_SIZE] = data_bytes[:MINIX_BLOCK_SIZE]

    def _read_block(self, block_num):
        """Read a block from disk"""
        offset = block_num * MINIX_BLOCK_SIZE
        return self.disk[offset : offset + MINIX_BLOCK_SIZE]

    def create_root(self):
        """Create root directory"""
        root_zone = FIRST_DATA_ZONE

        root_inode = MinixInode(
            mode=MINIX_S_IFDIR | 0o755,
            uid=0,
            size=2 * sizeof(MinixDirent),
            gid=0,
            nlinks=2,
        )
        root_inode.i_zone[0] = root_zone
        self.inodes[1] = root_inode

        # Create root directory entries (. and ..)
        entries = bytearray()
        entries += struct_to_bytes(MinixDirent(1, "."))
        entries += struct_to_bytes(MinixDirent(1, ".."))
        self._write_block(root_zone, entries)

    def add_dir_entry(self, dir_ino, name, child_ino):
        """Add an entry to a directory"""
        dir_inode = self.inodes[dir_ino]

        if not (dir_inode.i_mode & MINIX_S_IFDIR):
            raise ValueError(f"Inode {dir_ino} is not a directory")

        zone = dir_inode.i_zone[0]
        if zone == 0:
            zone = self._alloc_zone()
            dir_inode.i_zone[0] = zone

        dir_data = bytearray(self._read_block(zone))

        num_entries = dir_inode.i_size // sizeof(MinixDirent)
        new_entry = struct_to_bytes(MinixDirent(child_ino, name))

        offset = num_entries * sizeof(MinixDirent)
        if offset + sizeof(MinixDirent) > MINIX_BLOCK_SIZE:
            raise RuntimeError(f"Directory {dir_ino} is full")

        dir_data[offset : offset + sizeof(MinixDirent)] = new_entry
        dir_inode.i_size += sizeof(MinixDirent)

        self._write_block(zone, dir_data)

    def create_directory(self, parent_ino, name, mode=0o755):
        """Create a new directory"""
        ino = self._alloc_inode()
        zone = self._alloc_zone()

        inode = MinixInode(
            mode=MINIX_S_IFDIR | mode,
            uid=0,
            size=2 * sizeof(MinixDirent),
            gid=0,
            nlinks=2,
        )
        inode.i_zone[0] = zone
        self.inodes[ino] = inode

        # Create . and .. entries
        entries = bytearray()
        entries += struct_to_bytes(MinixDirent(ino, "."))
        entries += struct_to_bytes(MinixDirent(parent_ino, ".."))
        self._write_block(zone, entries)

        # Add to parent directory
        self.add_dir_entry(parent_ino, name, ino)
        self.inodes[parent_ino].i_nlinks += 1

        return ino

    def create_file(self, parent_ino, name, data, mode=0o644):
        """Create a new file with data"""
        ino = self._alloc_inode()

        # Calculate how many zones we need
        num_zones = (len(data) + MINIX_BLOCK_SIZE - 1) // MINIX_BLOCK_SIZE

        # Max zones is 7 direct + 512 indirect = 519 zones
        if num_zones > 7 + 512:
            raise RuntimeError(
                f"File too large ({len(data)} bytes, max is {(7 + 512) * MINIX_BLOCK_SIZE} bytes)"
            )

        inode = MinixInode(
            mode=MINIX_S_IFREG | mode, uid=0, size=len(data), gid=0, nlinks=1
        )

        # Allocate direct zones (0-6)
        direct_zones = min(num_zones, 7)
        for i in range(direct_zones):
            zone = self._alloc_zone()
            inode.i_zone[i] = zone

            start = i * MINIX_BLOCK_SIZE
            end = min(start + MINIX_BLOCK_SIZE, len(data))
            block_data = data[start:end]
            self._write_block(zone, block_data)

        # Allocate indirect zones if needed (blocks 7-518)
        if num_zones > 7:
            indirect_zone = self._alloc_zone()
            inode.i_zone[7] = indirect_zone

            indirect_block = bytearray(MINIX_BLOCK_SIZE)

            num_indirect = num_zones - 7
            for i in range(num_indirect):
                zone = self._alloc_zone()

                offset = i * 2
                indirect_block[offset : offset + 2] = zone.to_bytes(
                    2, byteorder="little"
                )

                block_idx = 7 + i
                start = block_idx * MINIX_BLOCK_SIZE
                end = min(start + MINIX_BLOCK_SIZE, len(data))
                block_data = data[start:end]
                self._write_block(zone, block_data)

            self._write_block(indirect_zone, indirect_block)

        self.inodes[ino] = inode
        self.add_dir_entry(parent_ino, name, ino)

        return ino

    def write_disk_image(self, filename):
        """Write the filesystem to a disk image file"""
        # Block 0 (0x000-0x3FF): Boot block (all zeros, unused)
        # Block 1 (0x400-0x7FF): Superblock
        sb_bytes = struct_to_bytes(MinixSuperblock())
        self.disk[MINIX_BLOCK_SIZE : MINIX_BLOCK_SIZE + len(sb_bytes)] = sb_bytes

        # Block 2 (sectors 4-5, 0x400-0x5FF): Inode bitmap
        self._write_block(2, self.imap)

        # Block 3 (sectors 6-7, 0x600-0x7FF): Zone bitmap
        self._write_block(3, self.zmap)

        # Blocks 4-26 (sectors 8+): Inode table
        # Note: Inode 0 is invalid and not stored on disk
        # Position 0 = inode 1, position 1 = inode 2, etc.
        inodes_per_block = MINIX_BLOCK_SIZE // sizeof(MinixInode)
        for block_idx in range(INODE_TABLE_BLOCKS):
            block_data = bytearray()
            for i in range(inodes_per_block):
                table_position = block_idx * inodes_per_block + i
                inode_num = table_position + 1  # Position 0 = inode 1
                if inode_num < NINODES:
                    block_data += struct_to_bytes(self.inodes[inode_num])
                else:
                    block_data += b"\x00" * sizeof(MinixInode)
            self._write_block(4 + block_idx, block_data)

        # Write disk image to file
        with open(filename, "wb") as f:
            f.write(self.disk)

        print(f"Created disk image: {filename}")
        print(f"  Size: {len(self.disk)} bytes ({len(self.disk) // 1024} KB)")
        print(f"  Inodes used: {self.next_inode} / {NINODES}")
        print(f"  Zones used: {self.next_zone} / {NZONES}")


def add_directory_tree(fs, parent_ino, source_path):
    """Recursively add a directory tree to the filesystem"""
    source = Path(source_path)
    entries = sorted(source.iterdir(), key=lambda p: p.name)

    for entry in entries:
        if entry.name.startswith("."):
            continue

        if len(entry.name) > MINIX_NAME_LEN:
            print(f"Warning: Truncating '{entry.name}' to {MINIX_NAME_LEN} chars")
            name = entry.name[:MINIX_NAME_LEN]
        else:
            name = entry.name

        if entry.is_dir():
            print(f"Adding directory: {entry.relative_to(source.parent)}")
            dir_ino = fs.create_directory(parent_ino, name)
            add_directory_tree(fs, dir_ino, entry)
        elif entry.is_file():
            print(
                f"Adding file: {entry.relative_to(source.parent)} ({entry.stat().st_size} bytes)"
            )
            with open(entry, "rb") as f:
                data = f.read()

            mode = 0o755 if os.access(entry, os.X_OK) else 0o644
            fs.create_file(parent_ino, name, data, mode)


def main():
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <source_directory> <output_image>")
        return 1

    source_dir = sys.argv[1]
    output_file = sys.argv[2]

    if not os.path.isdir(source_dir):
        print(f"Error: '{source_dir}' is not a directory")
        return 1

    print(f"Creating MinixFS v1 image from: {source_dir}\n")

    fs = MinixFS()
    fs.create_root()
    add_directory_tree(fs, MINIX_ROOT_INO, source_dir)

    print()
    fs.write_disk_image(output_file)

    return 0


if __name__ == "__main__":
    sys.exit(main())
