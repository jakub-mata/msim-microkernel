#ifndef _MM_HEAP_HELPER_H
#define _MM_HEAP_HELPER_H

#include <adt/list.h>
#include <lib/print.h>
#include <mm/heap.h>
#include <types.h>

#define WRITE_CONSTANT 0xDEADBEEF

bool is_mem_available(uintptr_t mem_ptr);
int setup_first_header(list_t* heap_blocks, uintptr_t heap_start, uintptr_t heap_end);

#endif
