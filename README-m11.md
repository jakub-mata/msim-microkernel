# Milestone 11: MinixFS

In this milestone, you will implement a minimal file system inspired by the
Minix file system. The file system will provide basic functionality for
creating, reading, writing, and deleting files and directories. You will use the
filesystem in the next milestone to run the first process in your kernel.

Minix was a simple Unix-like operating system developed in the 1980s. Its file
system was designed to be simple and easy to implement, making it a good choice
for educational purposes. MinixFS served as the base for the development of the
early versions of the Extended File System (ext).

## Implementation

If we were to look at a disk that has been used with the Minix operating system
(and thus formatted with the Minix file system), we would see that it is divided
into several regions:

The first region is the _boot block_, which contains the bootloader code. The
boot block is not used and can be ignored for the purposes of this assignment.
The second region is the _superblock_, which contains metadata about the file
system itself and also serves as a reference point for locating other structures
on the disk. The superblock contains information such as the total number of
blocks, the number of inodes, and the size of each block. Following the
superblock are the _inode_ and _zone_ bitmaps, which track which inodes and
zones are in use. The inode bitmap is used to track which inodes are allocated,
while the zone bitmap tracks which zones (data blocks) are in use. While inodes
store metadata about files and directories, zones store the actual data. After
the bitmaps, we have the actual inode data structures and the data zones.

The solution to this milestone should provide the implementation of the
functions declared in [minix.h](kernel/include/fs/minix.h), except for the
functions related to the extension task.

The implementation assumes there will be only a single Minix file system
instance mounted, hende the function `minixfs_get_current`. On the other hand,
all other functions always work with a `minix_t` structure and should be ready
in case there are multiple Minix filesystems mounted and available.

For more information about the Minix file system, please refer to the reference
material provided below.

## Extension: File creation and directory management

Extend the functionality of your Minix file system implementation to support
creating directories and files.

## Reference

For more details about the structures, please see your
`kernel/include/fs/minix.h` header file.

### General concepts

Unlike random access memory, which can be accessed practically any way,
a disk is addressed in _sectors_. A sector is a contiguous sequence of
bytes, and the size of a sector is fixed for a given disk. In our case,
we will assume the size of a sector is 512 bytes.

The underlying memory of the disk is organized by the file system into
_blocks_ [^1]. A block is a contiguous sequence of sectors, and the size
of a block is fixed for a given file system. In our case, we will assume
the size of a block is 1024 bytes, which means that each block consists
of 2 sectors.

### MinixFS layout

If we were to take a look at a disk image formatted with the Minix file
system, we would see distinct regions of the disk containing different
types of data.

| **Region name** | **Purpose**                       | **Size (blocks)** |
| --------------- | --------------------------------- | ----------------- |
| Boot block      | Bootloader code on bootable disks | 1                 |
| Superblock      | File system metadata              | 1                 |
| Inode bitmap    | Bitmap of allocated inodes        | 1                 |
| Zone bitmap     | Bitmap of allocated zones         | 1                 |
| Inode table     | Table of inodes                   | 2                 |
| Data blocks     | Blocks containing file data       | Rest of the disk  |

File data is stored in _zones_. A zone is simply one block of data on
the disk, identified by its zone number. When a file is created, the
filesystem allocates one or more zones to hold its content and records
which zones belong to the file in the file's inode. The zone bitmap
tracks which zones are currently in use.

Note that the the sizes of both bitmaps and the inode table in the table
above are set as an example that is sufficient for completing this
course. The inode bitmap and inode table must be consistent: if you want
to support `N` inodes, the inode bitmap needs `ceil(N / BLOCK_SIZE * 8)`
blocks and the inode table needs `ceil(N / (BLOCK_SIZE / sizeof(inode))`
blocks. With a 1-block inode bitmap and a 2-block inode table, the file
system supports up to 64 inodes.

#### Superblock

The superblock is always located at block 1 and describes the filesystem
itself. It must be read and validated before any other region locations
are derived from the values it contains.

| **Field**         | **Meaning**                                               |
| ----------------- | --------------------------------------------------------- |
| `s_ninodes`       | Total number of inodes the filesystem supports            |
| `s_nzones`        | Total number of zones (including metadata zones)          |
| `s_imap_blocks`   | Size of the inode bitmap in blocks                        |
| `s_zmap_blocks`   | Size of the zone bitmap in blocks                         |
| `s_firstdatazone` | Block number of the first data zone                       |
| `s_magic`         | Magic number identifying a valid MinixFS image (`0x137F`) |
| `s_state`         | Whether the filesystem was cleanly unmounted (1 = clean)  |

Upon mounting, the magic number should be checked first. If it does not
match `0x137F`, the disk does not contain a valid MinixFS filesystem and
mounting should be aborted.

#### Inodes

Every file and directory in the filesystem is represented by an _inode_.
An inode stores metadata about the file --- its size, type, permissions,
and the locations of its data on disk --- but not its name. The name is
stored in the parent directory instead. The most important fields of an
inode are:

| **Field**      | **Meaning**                                                  |
| -------------- | ------------------------------------------------------------ |
| `i_mode`       | File type (regular file, directory, ...) and permission bits |
| `i_size`       | File size in bytes                                           |
| `i_nlinks`     | Number of hard links pointing to this inode                  |
| `i_zone[0..6]` | Direct pointers to the first 7 data zones                    |
| `i_zone[7]`    | Pointer to an indirect zone (see below)                      |
| `i_zone[8]`    | Pointer to a double-indirect zone (see below)                |

Inodes are numbered starting from 1. Inode number 0 is reserved as a
null value meaning "no inode" and must never be allocated. Inode 1 is
always the root directory.

##### Zone pointers

The `i_zone` array records where the file's data lives on disk. For
small files, the first seven entries suffice --- each holds a zone
number pointing directly to 1024 bytes of file data, covering files up
to 7 KB. For larger files, `i_zone[7]` points to an _indirect block_: a
zone that contains up to 512 zone numbers, each pointing to a further 1
KB of data. This extends the addressable range by 512 KB. For even
larger files, `i_zone[8]` points to a *double-indirect block*: a zone
containing up to 512 pointers to indirect blocks, each of which in turn
contains up to 512 data zone pointers.

A zone pointer value of 0 means that zone has not been allocated yet.

#### Directory entries

A directory is stored as an ordinary file whose content is a flat array
of fixed-size _directory entries_. Each entry is 16 bytes:

| **Field**         | **Meaning**                                                 |
| ----------------- | ----------------------------------------------------------- |
| `inode` (2 bytes) | Inode number of the file; 0 means the entry is unused       |
| `name` (14 bytes) | Filename, not null-terminated if exactly 14 characters long |

Every directory contains at least two entries: `.` pointing to the
directory itself, and `..` pointing to its parent. When a file is
deleted, its directory entry is marked unused by setting the inode field
to 0, but the entry itself remains in place as an empty slot that can be
reused by a future file creation.

### Sources

- [Introduction to Minix File
  System](http://ohm.hgesser.de/sp-ss2012/Intro-MinixFS.pdf)
- [Original Minix implementation](https://github.com/gdevic/minix1)
- [Interactive MinixFS disk image viewer](https://labvirtual.webs.upv.es/minixfsviewer.html)
  - Browser Java applet, works with [IcedTea-Web](https://github.com/AdoptOpenJDK/IcedTea-Web)
    (Java web start) and certain Java versions (17 seems to be a good choice)
  - Browsing i-nodes works (browsing the directory structure does not)

[^1]:
    File system blocks might be approached as the "smallest unit of work" the
    file system operates with. For exmaple, one of the consequences of this is that
    we cannot have smaller files than the size of a block, because the file system
    will always allocate at least one block for a file, even if the file is empty.
