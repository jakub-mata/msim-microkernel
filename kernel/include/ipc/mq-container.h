#ifndef _MQ_CONTAINER_H
#define _MQ_CONTAINER_H

#include <adt/list.h>
#include <ipc/mqueue.h>
#include <lib/fourcc.h>

void mq_container_init(list_t* container);
mqueue_t* mq_container_find(list_t* container, fourcc_t name);
void mq_container_append(list_t* container, mqueue_t* q);
void mq_container_remove(mqueue_t* q);

#endif // _MQ_CONTAINER_H
