// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <debug.h>
#include <debug/code.h>
#include <drivers/timer.h>
#include <exc.h>
#include <proc/scheduler.h>
#include <proc/thread.h>

#ifndef KERNEL_SCHEDULER_QUANTUM
/** Scheduling quantum default. */
#define KERNEL_SCHEDULER_QUANTUM 3000
#endif

#define DEBUG
//  Queue of threads ready to be run. Managed by the scheduler.
static list_t thread_queue;

/** Initialize support for scheduling.
 *
 * Called once at system boot.
 */
void scheduler_init(void) {
    list_init(&thread_queue);
}

/** Marks given thread as ready to be executed.
 *
 * It is expected that this thread would be added at the end
 * of the queue to run in round-robin fashion.
 *
 * @param thread Thread to make runnable. The thread's link is assumed to be
 * instantiated.
 */
void scheduler_add_ready_thread(thread_t* thread) {
    if (thread == NULL)
        return;
    thread->state = THREAD_STATE_READY;
    bool sip = interrupts_disable();
    list_append(&thread_queue, &thread->waiting_queue);
    interrupts_restore(sip);
}

/** Removes given thread from scheduling.
 *
 * Expected to be called when thread is suspended, terminates execution
 * etc.
 *
 * @param thread Thread to remove from the queue.
 */
void scheduler_remove_thread(thread_t* thread) {
    bool sip = interrupts_disable();
    list_remove(&thread->waiting_queue);
    interrupts_restore(sip);
}

/** Switch to next thread in the queue. */
void scheduler_schedule_next(void) {
    bool sip = interrupts_disable();
    thread_t* current = thread_get_current();

    while (list_is_empty(&thread_queue)) {
        if (current != NULL && current->state == THREAD_STATE_RUNNING) {
            timer_interrupt_after(KERNEL_SCHEDULER_QUANTUM);
            interrupts_restore(sip);
            return;
        }
        csr_set(sie, CSR_SIE_SEIE);
        interrupts_restore(true);
        __asm__ volatile("wfi");
        interrupts_disable();
    }
    thread_t* next = list_container_of(list_pop(&thread_queue), thread_t, waiting_queue);

    timer_interrupt_after(KERNEL_SCHEDULER_QUANTUM);
    thread_switch_to(next);
    interrupts_restore(sip);
}
