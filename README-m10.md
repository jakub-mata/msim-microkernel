# Milestone 10: Disk Driver

The goal of this milestone is to implement a simple block device driver.
In next milestone you will use it as the backing storage when implementing
a file system.


## Driver Implementation

To implement a block device driver, we will first outline the necessary terminology
and concepts.

Unlike random access memory, which allows reading and writing of individual bytes
at (virtually) any address, block devices operate on fixed-size blocks of data.
A _sector_ is the minimal addressable unit on a disk, typically ranging from 512
bytes to several kilobytes in size. Block devices are designed to efficiently
read and write these sectors.
Another issue is how we actually transfer data to and from the block device.
The emulated disk device in MSIM implements Direct Memory Access (DMA), which
allows the disk to transfer data from the emulated disk directly into system
memory.

In this part, you will implement a simple block device driver that can read
and write sectors from and to the emulated disk device. The driver should
provide the functions declared in [disk.h](kernel/include/drivers/disk.h).

The MSIM disk device uses memory-mapped I/O (MMIO) to communicate with the CPU.
In memory, the disk device is mapped to a specific physical address where it
exposes its registers.
The driver should communicate with the disk device as described in the
[MSIM `ddisk` device documentation](https://msim.readthedocs.io/en/latest/reference/devices.html#block-device-ddisk).

When working with devices such as a disk, we would like to know whether the
operation we requested has completed successfully, and if not, what went wrong.
The MSIM disk device provides a status register that can be used to check the
status of the last operation. The driver should read this register after each
operation and handle any errors appropriately.

The minimal solution can use busy waiting when polling the device if it has
completed operation.

The implementation assumes there will be only a single device available, hence
the function `disk_get_current`. On the other hand, all other functions, namely
`disk_read_sector` and `disk_write_sector` always work with a `disk_t` structure
and should be ready in case there are multiple drives available.


## Extension: Interrupt-Driven Block Device Driver

As mentioned earlier, the base solution uses a polling mechanism to wait for
the disk operations to complete. This blocks the current task and may even prevent
other tasks from executing.

The implementation of a nonblocking driver requires changes to both the disk driver
and the scheduler. The idea is to initiate the disk operation and then yield
the CPU to another task. When the disk operation completes, an interrupt will be
generated (by the device itself), which will notify the driver that the operation
has finished. The driver can then wake up the task that initiated the operation.

A quick checklist of things that needs to be changed in order to support
interrupt-driven operations:

- Update the MSIM configuration to enable interrupts for the disk device. Because
  the disk is an external device, the `SEI` bit will be set in `scause` when
  the trap handler is invoked.
- The disk device now does not use the busy bit to indicate whether an operation is
  in progress. Instead, it uses the interrupt mechanism to notify the CPU when
  an operation has completed. After handling the interrupt, the driver should
  acknowledge the interrupt by writing to the appropriate register.
- Use an appropriate synchronization mechanism to block the task that initiated
  the disk operation until the operation completes.
- Because the disk operations are now nonblocking, the driver needs to
  remember the state of the current operation (e.g., which sector is being read or
  written, the buffer to read/write to/from, etc.) so that it can _actually_
  complete the operation when the interrupt is received.

Note that an interrupt-driven driver may actually lead to a situation when
there are not ready threads in the system. This situation could not have
happened in the original milestones M01-M07. There are several approaches possible,
one of them might include using the `wfi` instruction.
