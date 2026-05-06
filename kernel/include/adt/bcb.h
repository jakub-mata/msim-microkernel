#ifndef _BCB_H
#define _BCB_H

#include <errno.h>
#include <proc/mutex.h>
#include <types.h>

typedef struct bounded_circular_buffer {
    int size;
    int capacity;
    int head;
    char** buffer;
    mutex_t lock;
} bcb_t;

errno_t bcb_init(bcb_t* bcb, int capacity);
bool bcb_is_empty(bcb_t* bcb);
errno_t bcb_append(bcb_t* bcb, const char* content, size_t size);
errno_t bcb_pop(bcb_t* bcb, size_t size, void* buffer);
void bcb_destroy(bcb_t* bcb);

#endif // _BCB_H
