#include <ipc/mq-container.h>
#include <proc/mutex.h>

mutex_t mq_container_lock;

void mq_container_init(list_t* container) {
    list_init(container);
    mutex_init(&mq_container_lock);
}

mqueue_t* mq_container_find(list_t* container, fourcc_t name) {
    mutex_lock(&mq_container_lock);
    list_foreach(*container, mqueue_t, link, q) {
        dprintk("Found q: %d\n", q->name);
        if (q->name == name) {
            mutex_unlock(&mq_container_lock);
            return q;
        }
    }
    mutex_unlock(&mq_container_lock);
    return NULL;
}

void mq_container_append(list_t* container, mqueue_t* q) {
    mutex_lock(&mq_container_lock);
    list_append(container, &q->link);
    mutex_unlock(&mq_container_lock);
}

void mq_container_remove(mqueue_t* q) {
    mutex_lock(&mq_container_lock);
    // Race condition when destroy called twice
    if (q == NULL) {
        return;
    }
    list_remove(&q->link);
    mutex_unlock(&mq_container_lock);
}
