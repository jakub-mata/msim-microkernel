// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <exc.h>
#include <proc/mutex.h>
#include <proc/thread.h>

typedef struct mutex_waiter {
    link_t link;
    thread_t* thread;
} mutex_waiter_t;

/** Initializes given mutex.
 *
 * @param mutex Mutex to initialize.
 * @return Error code.
 * @retval EOK Mutex was successfully initialized.
 */
errno_t mutex_init(mutex_t* mutex) {
    if (mutex == NULL)
        return EINVAL;
    bool sip = interrupts_disable();
    mutex->locked = false;
    mutex->owner = NULL;
    interrupts_restore(sip);
    return EOK;
}

/** Destroys given mutex.
 *
 * The function must panic if the mutex is still locked when being destroyed.
 *
 * @param mutex Mutex to destroy.
 */
void mutex_destroy(mutex_t* mutex) {
    if (mutex == NULL)
        return;
    bool sip = interrupts_disable();
    if (mutex->locked)
        panic("mutex_destroy called on locked mutex");
    interrupts_restore(sip);
}

/** Locks the mutex.
 *
 * Note that when this function returns, the mutex must be locked.
 *
 * @param mutex Mutex to be locked.
 */
void mutex_lock(mutex_t* mutex) {
    if (mutex == NULL)
        return;
    bool sip = interrupts_disable();
    while (mutex->locked)
        thread_yield();
    mutex->locked = true;
    mutex->owner = thread_get_current();
    interrupts_restore(sip);
}

/** Unlocks the mutex.
 *
 * Note that when this function returns, the mutex might be already locked
 * by a different thread.
 *
 * This function shall panic if the mutex is unlocked by a different thread
 * than the one that locked it.
 *
 * The current implementation does not check whether the mutex is locked or
 * not - if unlocked, it essentially does nothing.
 *
 * @param mutex Mutex to be unlocked.
 */
void mutex_unlock(mutex_t* mutex) {
    if (mutex == NULL)
        return;
    bool sip = interrupts_disable();
    if (mutex->owner != thread_get_current())
        panic("mutex_unlock called on mutex held by a different thread");
    mutex->owner = NULL;
    mutex->locked = false;
    interrupts_restore(sip);
    return;
}

/** Try to lock the mutex without waiting.
 *
 * If the mutex is already locked, do nothing and return EBUSY.
 *
 * @param mutex Mutex to be locked.
 * @return Error code.
 * @retval EOK Mutex was successfully locked.
 * @retval EBUSY Mutex is currently locked by a different thread.
 */
errno_t mutex_trylock(mutex_t* mutex) {
    if (mutex == NULL)
        return EINVAL;
    bool sip = interrupts_disable();
    if (mutex->locked) {
        interrupts_restore(sip);
        return EBUSY;
    }
    mutex->owner = thread_get_current();
    mutex->locked = true;
    interrupts_restore(sip);
    return EOK;
}
