# Milestone 12: Init process

In this milestone, you will take the first step for a more featureful userspace.
After completing this milestone, you should be able to boot your kernel all
the way to userspace from an init program read from disk.

The process creation will now have two options for creating it: load it
from memory (as implemented in milestone 07) or load it from disk where
the binary will be identified by inode number.

## Implementation

In `kernel_main`, remove the logic for creating a process from a fixed address
and replace it with loading `INIT_PROCESS_NAME` binary from disk.

For future use, also implement the `process_get_by_pid` function.

The second function implies the need of having identifiers for processes. This
will come in handy when implementing inter-process communication. The `pid_t`
type should be used to identify a process.

It is expected you will use a simple incremental counter without any need to
check for overflows.

## Extension: Lazy loading of process code into memory

To successfully complete the base assignment, it is expected that the entirety
of the process code will be copied to memory before the process starts. That
is fine but it creates a memory pressure when all the frames need to be
allocated at once.

That is normally solved by allocating the frames on demand and, also, reading
the application binary lazily from the disk.

The suggested approach requires making changes to the virtual address page
mapping, so the leaf nodes of the PTE do not get their frames allocated on
creation but on demand. They must also distinguish whether the memory is
backed by anonymous frames (i.e., heap space) or by disk blocks (i.e., binary
image).

## Notes on development

This milestone changes the directory structure for userspace applications.
In the [`userspace/apps`](`userspace/apps`) directory, you can create your own
applications (beside `init`) that will get packaged into a single disk file. The
disk file is automatically generated in the `userspace` directory by running
`make` in the project directory.

The userspace tests available until now should work the same, they just get
packaged into a disk.
