// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <debug.h>
#include <debug/code.h>
#include <drivers/timer.h>
#include <exc.h>
#include <proc/scheduler.h>
#include <proc/sem.h>
#include <proc/thread.h>

/** Initializes given semaphore.
 *
 * @param sem Semaphore to initialize.
 * @param value Initial semaphore value (1 effectively creates mutex).
 * @return Error code.
 * @retval EOK Semaphore was successfully initialized.
 */
errno_t sem_init(sem_t* sem, int value) {
    panic_if(sem == NULL, "Sem should not be NULL");
    sem->value = value;
    list_init(&sem->process_queue);
    return EOK;
}

/** Destroys given semaphore.
 *
 * The function must panic if there are threads waiting for this semaphore.
 *
 * @param sem Semaphore to destroy.
 */
void sem_destroy(sem_t* sem) {
    panic_if(sem == NULL, "Sem should not be NULL");
    bool state = interrupts_disable();
    panic_if(!list_is_empty(&sem->process_queue), "Watch out!!! process_queue is not empty");
    sem->value = -1;
    interrupts_restore(state);
}

/** Get current value of the semaphore.
 *
 * @param sem Semaphore to query.
 * @return Current semaphore value.
 */
int sem_get_value(sem_t* sem) {
    return sem->value;
}

/** Locks (downs) the semaphore.
 *
 * Decrement the value of this semaphore. If the new value would be negative,
 * block and wait for someone to call sem_post() first.
 *
 * @param sem Semaphore to be locked.
 */
void sem_wait(sem_t* sem) {
    bool state = interrupts_disable();
    if (sem->value > 0) {
        sem->value--;
        interrupts_restore(state);
        return;
    }
    thread_t* curr_thread = thread_get_current();
    list_append(&sem->process_queue, &curr_thread->sem_queue);
    thread_suspend();
    interrupts_restore(state);
}

/** Unlocks (ups/signals) the sempahore.
 *
 * Increment the value of this semaphore or wake-up one of blocked threads
 * inside sem_wait().
 *
 * @param sem Semaphore to be unlocked.
 */
void sem_post(sem_t* sem) {
    bool state = interrupts_disable();
    if (list_is_empty(&sem->process_queue))
        sem->value++;
    else {
        link_t* thread_link = list_pop(&sem->process_queue);
        thread_t* thread_to_wake = list_item(thread_link, thread_t, sem_queue);
        thread_wakeup(thread_to_wake);
    }
    interrupts_restore(state);
}

/** Try to lock the semaphore without waiting.
 *
 * If the call to sem_wait() would block, do nothing and return EBUSY.
 *
 * @param sem Semaphore to be locked.
 * @return Error code.
 * @retval EOK Semaphore was successfully locked.
 * @retval EBUSY Semaphore has value of 0 and locking would block.
 */
errno_t sem_trywait(sem_t* sem) {
    bool state = interrupts_disable();
    if (sem->value == 0) {
        interrupts_restore(state);
        return EBUSY;
    } else {
        sem->value--;
        interrupts_restore(state);
        return EOK;
    }
}
