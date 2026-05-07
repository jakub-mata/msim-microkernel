// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <adt/list.h>
#include <ipc/mq-container.h>
#include <ipc/mqueue.h>
#include <lib/fourcc.h>
#include <lib/string.h>
#include <mm/heap.h>
#include <proc/mutex.h>
#include <types.h>

static list_t mq_container;

static void mq_init(mqueue_t* q, size_t capacity);
static mqueue_t* mq_create(fourcc_t name, size_t max_msgs, size_t max_size);

/** Initialize message queues
 *
 * This function should be called once during kernel initialization.
 */
void mqueue_init(void) {
    mq_container_init(&mq_container);
}

inline static bool invalid_queue_parameters(fourcc_t name, size_t max_msgs, size_t msg_size) {
    return name == 0 || max_msgs == 0 || msg_size == 0;
}
inline static bool invalid_send_parameters(fourcc_t name, const char* msg, size_t size) {
    return name == 0 || msg == NULL || size == 0;
}
inline static bool invalid_recv_parameters(fourcc_t name, void* buf, size_t* size) {
    return name == 0 || buf == NULL || size == NULL;
}

static void mq_init(mqueue_t* q, size_t capacity) {
    q->name = 0;
    q->max_msgs = 0;
    q->msg_size = 0;
    bcb_init(&q->msg_buffer, (int)capacity);
    mutex_init(&q->buffer_lock);
    sem_init(&q->payload, 0);
    link_init(&q->link);
}

static mqueue_t* mq_create(fourcc_t name, size_t max_msgs, size_t max_size) {
    mqueue_t* q = (mqueue_t*)kmalloc(sizeof(mqueue_t));
    if (q == NULL) {
        return NULL;
    }
    mq_init(q, max_msgs);
    q->name = name;
    q->max_msgs = max_msgs;
    q->msg_size = max_size;
    return q;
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
    if (invalid_queue_parameters(name, max_msgs, msg_size)) {
        return EINVAL;
    }
    if (mq_container_find(&mq_container, name) != NULL) {
        return EOK;
    }

    mqueue_t* new_q = mq_create(name, max_msgs, msg_size);
    if (new_q == NULL) {
        return ENOMEM;
    }
    mq_container_append(&mq_container, new_q);
    return EOK;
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
    if (invalid_send_parameters(name, msg, size)) {
        return EINVAL;
    }
    if (strlen(msg) > size) {
        dprintk("Warning: msg size does not match!\n\tActual: %d\n\tProclaimed: %d\n", strlen(msg), size);
    }
    dprintk("Trying to send a message...\n");
    mqueue_t* q = mq_container_find(&mq_container, name);
    if (q == NULL) {
        dprintk("No such queue found: %x\n", name);
        return EINVAL;
    }
    if (size > q->msg_size) {
        dprintk("Msg size greater than max msg size!\n\tMax: %d\n\tGot: %d\n", q->msg_size, size);
        return EINVAL;
    }

    mutex_lock(&q->buffer_lock);
    errno_t err = bcb_append(&q->msg_buffer, msg, size);
    if (err == EOK) {
        sem_post(&q->payload);
    }
    mutex_unlock(&q->buffer_lock);
    return err;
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
    if (invalid_recv_parameters(name, buf, size)) {
        return EINVAL;
    }
    dprintk("Trying to receive a message...\n");
    mqueue_t* q = mq_container_find(&mq_container, name);
    if (q == NULL) {
        return EINVAL;
    }

    mutex_lock(&q->buffer_lock);
    if (bcb_is_empty(&q->msg_buffer)) {
        mutex_unlock(&q->buffer_lock);
        return EBUSY;
    }
    sem_wait(&q->payload); // Non-blocking as the buffer is not empty
    *size = q->msg_size;
    errno_t err = bcb_pop(&q->msg_buffer, *size, buf);
    mutex_unlock(&q->buffer_lock);
    return err;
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
    if (invalid_recv_parameters(name, buf, size)) {
        return EINVAL;
    }
    dprintk("Trying to receive (blocking) a message...\n");
    mqueue_t* q = mq_container_find(&mq_container, name);
    if (q == NULL) {
        return EINVAL;
    }

    sem_wait(&q->payload);
    mutex_lock(&q->buffer_lock);
    panic_if(bcb_is_empty(&q->msg_buffer), "Empty buffer after producer signal");
    *size = q->msg_size;
    errno_t err = bcb_pop(&q->msg_buffer, *size, buf);
    if (err != EOK) {
        dprintk("Failed bcb pop. Signaling back...");
        sem_post(&q->payload);
    }
    mutex_unlock(&q->buffer_lock);
    return err;
}

/** Destroy a message queue.
 *
 * @param name Name of the queue
 * @return Error code
 * @retval EOK    Queue destroyed
 * @retval EINVAL Queue not found
 */
errno_t mq_destroy(fourcc_t name) {
    mqueue_t* q = mq_container_find(&mq_container, name);
    if (q == NULL) {
        return EINVAL;
    }
    mq_container_remove(q);
    bcb_destroy(&q->msg_buffer);
    mutex_destroy(&q->buffer_lock);
    kfree(q);
    return EOK;
}
