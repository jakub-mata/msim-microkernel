#include <adt/bcb.h>
#include <lib/string.h>
#include <mm/heap.h>
#include <proc/mutex.h>

errno_t bcb_init(bcb_t* bcb, int capacity) {
    panic_if(bcb == NULL || capacity == 0, "Null bounded buffer or size");
    mutex_init(&bcb->lock);
    bcb->size = 0;
    bcb->capacity = capacity;
    bcb->head = 0;
    bcb->buffer = kmalloc(sizeof(char*) * capacity);
    if (bcb->buffer == NULL) {
        return ENOMEM;
    }
    return EOK;
}

static int bcb_idx_nth(bcb_t* bcb, int n) {
    return (bcb->head + n) % bcb->capacity;
}

static char* bcb_item_nth(bcb_t* bcb, int n) {
    int idx = bcb_idx_nth(bcb, n);
    return bcb->buffer[idx];
}

static void move_head(bcb_t* bcb) {
    int next_head = bcb_idx_nth(bcb, 1);
    bcb->head = next_head;
}

bool bcb_is_empty(bcb_t* bcb) {
    return bcb->size == 0;
}

errno_t bcb_append(bcb_t* bcb, const char* content, size_t size) {
    panic_if(bcb == NULL || content == NULL, "BCB or content null");
    if (bcb->size >= bcb->capacity) {
        return EBUSY;
    }

    int append_idx = bcb_idx_nth(bcb, bcb->size);
    bcb->buffer[append_idx] = kmalloc(size);
    if (bcb->buffer[append_idx] == NULL) {
        return ENOMEM;
    }

    memcpy(bcb->buffer[append_idx], content, size);
    (bcb->size)++;
    return EOK;
}

errno_t bcb_pop(bcb_t* bcb, size_t size, void* buffer) {
    if (bcb_is_empty(bcb)) {
        return EINVAL;
    }
    int pop_idx = bcb->head;
    char* content = bcb->buffer[pop_idx];
    memcpy(buffer, content, size);
    kfree(content);
    move_head(bcb);
    (bcb->size)--;
    return EOK;
}

inline static void return_content(bcb_t* bcb) {
    int content_idx = bcb->head;
    for (int i = 0; i < bcb->size; i++) {
        char* content = bcb_item_nth(bcb, content_idx);
        kfree(content);
        content_idx++;
    }
};

void bcb_destroy(bcb_t* bcb) {
    if (bcb == NULL) {
        return;
    }
    return_content(bcb);
    kfree(bcb->buffer);
    mutex_destroy(&bcb->lock);
}
