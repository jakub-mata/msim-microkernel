# Milestone 14: Inter-process communication

In this milestone, you will add a simple inter-process communication mechanism
based on message queues. Finishing this milestone enables userspace processes to
exchange fixed-size messages through named kernel queues.

The queues implemented in this milestone are multiple-producer, single-consumer
(MPSC). Several processes may send messages to the same queue, but only one
thread is expected to receive from it.

## Implementation

To complete the base part of this milestone, implement named message queues with
non-blocking receive.

A queue is identified by a `fourcc_t` name. Creating a queue initializes a
bounded circular buffer with a fixed number of message slots and a fixed message
size. You are expected to allocate this buffer on queue creation. Opening an
already existing queue with the same name should succeed and use the existing
queue.

The base implementation should provide system calls and userspace wrappers for
creating or opening a queue, sending a message, receiving a message, and
destroying a queue. Sending appends one message to the queue tail, receiving
removes one message from the queue head, and messages must be delivered in FIFO
order.

The non-blocking receive operation should return an error when the queue is
empty. Sending may also be non-blocking and return an error when the queue is
full. It is sufficient to support messages whose size exactly matches the
message size configured for the queue.

## Extension: Blocking receive

Extend the receive operation with a blocking variant. If the queue is empty, the
calling receiver thread should be suspended until a sender adds a message to the
queue. If a message is already available, the blocking receive should behave like
the non-blocking one. Only one waiting receiver needs to be supported.

## Notes on development

- It is sufficient to keep all queues in a global list.
- Destroying a queue may assume that no process is still using it.
