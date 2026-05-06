// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <ipc/mqueue.h>

/** Initialize message queues
 *
 * This function should be called once during kernel initialization.
 */
void mqueue_init(void) {
}

/** Create or open a named message queue.
 *
 * If a queue with the given name already exists, the call succeeds and leaves
 * the existing queue unchanged. The implementation does not track ownership;
 * by convention, the queue is used as an MPSC queue with a single receiver.
 *
 * @param name     Queue name (fourcc).
 * @param max_msgs Capacity in number of messages.
 * @param msg_size Fixed size of each message slot in bytes.
 * @return Error code.
 * @retval EOK    Queue created or already exists.
 * @retval EINVAL Invalid parameters.
 * @retval ENOMEM Allocation failed.
 */
errno_t mq_lookup_or_create(fourcc_t name, size_t max_msgs, size_t msg_size) {
    return ENOIMPL;
}

/** Send a message to a queue (non-blocking).
 *
 * @param name Name of the queue.
 * @param msg  Message data; must point to exactly size bytes.
 * @param size Size of msg; must equal the queue's msg_size.
 * @return Error code.
 * @retval EOK    Message enqueued.
 * @retval EBUSY  Queue is full.
 */
errno_t mq_send(fourcc_t name, const void* msg, size_t size) {
    return ENOIMPL;
}

/** Receive a message from a queue (non-blocking).
 *
 * @param name Name of the queue.
 * @param buf  Buffer to copy the message into; must be at least msg_size bytes.
 * @param size Out: number of bytes written, always the queue's msg_size.
 * @return Error code.
 * @retval EOK    Message dequeued.
 * @retval EBUSY  Queue is empty.
 */
errno_t mq_recv(fourcc_t name, void* buf, size_t* size) {
    return ENOIMPL;
}

/** Receive a message from a queue, blocking while the queue is empty.
 *
 * @param name Name of the queue.
 * @param buf  Buffer to copy the message into; must be at least msg_size bytes.
 * @param size Out: number of bytes written, always the queue's msg_size.
 * @return Error code.
 * @retval EOK    Message dequeued.
 * @retval EINVAL Queue not found or invalid output pointer.
 */
errno_t mq_recv_blocking(fourcc_t name, void* buf, size_t* size) {
    return ENOIMPL;
}

/** Destroy a message queue.
 *
 * @param name Name of the queue
 * @return Error code
 * @retval EOK    Queue destroyed
 * @retval EINVAL Queue not found
 */
errno_t mq_destroy(fourcc_t name) {
    return ENOIMPL;
}
