
#ifndef _MM_HEAP_USERSPACE_H
#define _MM_HEAP_USERSPACE_H

#include <errno.h>
#include <mm/as.h>
#include <proc/thread.h>
#include <types.h>

void as_free(void* ptr);
void* as_malloc(size_t size);
void as_heap_init(as_t* as, size_t size);

#endif
