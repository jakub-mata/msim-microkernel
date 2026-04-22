# Milestone 13: Process spawning

In this milestone, you will continue extending the userspace capabilities of
your kernel. Finishing this milestone enables spawning processes from userspace
code, as well as waiting on them.

## Implementation

To complete the base part of this milestone, three new system calls need to be
implemented.

First, implement the system call responsible for looking up file inode number by
their name; see `userspace/libc/include/np/fs.h`. Now that userspace has a
mean to translate filenames into inode numbers, implement two process system
calls that will enable us to spawn processes and wait for them to finish; see
`userspace/libc/include/np/proc.h`.

Each one of the new system calls returns an error code, where `0` (zero)
indicates success.

## Notes on development

In UNIX-like operating systems, one would not operate directly on inode numbers
as these are _abstracted away_ as an implementation detail of the filesystem
used. Instead, each process would contain a file descriptor table that maps file
descriptors (integers) to open files. For simplicity, we will skip this
abstraction in this assignment.

## Extension: Virtual memory areas and `mmap`

Virtual memory areas (VMA) are contiguous blocks of virtual memory address space
that are used to make process memory more flexible, managable and more secure.
Currently, the process address space only has one VMA, which contains both the
user and kernel mappings.

Extend the address space logic to add support for virtual memory areas. Extract
necessary fields from the `as_t` struct into a new one, which will include the
start address, size of the area, information about physical pages belonging to
the area and a link to the next VMA of the process. When creating processes,
only create a VMA for the user pages -- the kernel range is static for each
process and does not need to be mapped.

Before implementing `mmap`, we will first mention that a simplification can be
made here -- instead of aligning mapped memory to the size of a page, it can be
megapage aligned. This simplifies freeing frames when destroying the address
space because it won't require a page table walk. One unpleasant consequence of
this approach is that even when mapping a small chunk of memory, the area would
consume a megapage-worth of virtual memory.

Finally, implement the `mmap` system call in
[`userspace/libc/src/mm.c`](userspace/libc/src/mm.c). The call maps `size` bytes
of the file identified by `ino`, starting at `offset`, into the process address
space, and returns the address of the new mapping. The kernel should pick the
mapping address automatically by walking the VMA list and placing the new region
directly after the last existing VMA.

The file contents can be loaded either eagerly or lazily. In the eager approach,
all pages are allocated and filled with file data immediately at `mmap` time. In
the lazy approach, only the VMA is created at `mmap` time, and the page fault
handler is extended to allocate frames and load file data on demand when pages
are first accessed. The eager approach is simpler to implement but wastes memory
if not all pages are accessed; the lazy approach is more efficient but requires
changes to the page fault handler.

When a page fault occurs in a lazily mapped region, the handler should look up
the VMA containing the faulting address, calculate the corresponding file
offset, allocate a fresh frame, read one page of file data into it, and insert
the mapping into the page table before returning. If the faulting address does
not belong to any VMA, the process should be killed as before.
