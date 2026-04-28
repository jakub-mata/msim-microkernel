// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <abi.h>
#include <adt/align.h>
#include <debug/code.h>
#include <drivers/sv32.h>
#include <errno.h>
#include <exc.h>
#include <lib/string.h>
#include <mm/as.h>
#include <mm/frame.h>
#include <mm/heap.h>
// #include <heap.c>
#include <proc/context.h>
#include <proc/scheduler.h>
#include <proc/thread.h>

/* The currently running thread. */
static thread_t* running_thread;
// extern uintptr_t kernel_stack_top;
/** Initialize support for threading.
 *
 * Called once at system boot.
 * Note the thread array need not be initialised.
 */
void threads_init(void) {
    running_thread = NULL;
}

/** A jump start for a newly created thread.
 *
 * It calls the thread's entry function with provided arguments. After
 * returning, it calls thread_finish for cleanup.
 */
static void thread_trampoline() {
    thread_t* self = thread_get_current();

    void* retval = self->entry_func(self->data);
    thread_finish(retval);

    // UNREACHABLE
    panic("unexpected end-of-function in thread_trampoline");
}

/** A helper initialisation function for newly created threads.
 *
 * Note a thread's context is not set here. If MAX_THREADS is reached,
 * an error is returned.
 *
 * @retval ETHRLIM When MAX_THREADS reached on the system.
 * @retval EINVAL Invalid arguments for creation.
 * @retval ENOMEM Failed to allocate space for a thread_t struct.
 */
static errno_t thread_structure_init(
        thread_t** thread_out,
        const char* name,
        thread_entry_func_t entry,
        void* data,
        bool should_create_as,
        size_t as_size) {
    if (thread_out == NULL)
        return EINVAL;

    thread_t* t = kmalloc(sizeof(thread_t));
    if (t == NULL)
        return ENOMEM;

    if (name != NULL) {
        size_t len = strlen(name) >= THREAD_NAME_MAX_LENGTH
                ? THREAD_NAME_MAX_LENGTH
                : strlen(name);
        strncpy(t->name, name, len);
        t->name[len] = '\0';
    }
    t->entry_func = entry;
    t->data = data;
    t->retval = NULL;
    t->is_joined = false;
    sem_init(&t->finished_sem, 0);
    t->state = THREAD_STATE_READY;
    if (should_create_as) {
        t->as = as_create(as_size, 0);
        if (t->as == NULL) {
            kfree(t);
            return ENOMEM;
        }
        // list_t userspace_heap;
        ////assert pokud uz existuje
        //// HEAP_SIZE = PROCESS_MEMORY_SIZE -
        // if (setup_first_header(&heap_blocks, heap_start, heap_end) == 0)
        ////my heap_init(); na dresu za heap s velikosti PROCESS_MEMORY_SIZE - zbytek (adresa heap - adresa 0 )

    } else {
        t->as = thread_get_current()->as;
        t->as->thread_owner_count++;
    }

    link_init(&t->waiting_queue);
    link_init(&t->sem_queue);
    *thread_out = t;
    return EOK;
}

static void free_thread_resource(thread_t* thread);

/**
 * Allocates space for the thread's stack. Sets thread's initial context.
 */
static errno_t stack_init(thread_t* thread) {
    if (thread == NULL)
        return EINVAL;

    // Allocate stack
    if (THREAD_STACK_SIZE == PAGE_SIZE) {
        errno_t err = frame_alloc(1, &thread->stack);
        if (err != EOK)
            return ENOMEM;
        thread->on_heap = false;
    } else {
        thread->stack = (uintptr_t)kmalloc(THREAD_STACK_SIZE);
        if (thread->stack == 0)
            return ENOMEM;
        thread->on_heap = true;
    }

    // Move the beginning of the stack to the other side (so it grows down)
    // and align it according to ABI
    uintptr_t stack_top = uintptr_align_down(thread->stack + THREAD_STACK_SIZE, ABI_STACK_ALIGNMENT);
    // Add space on the stack for arguments
    const size_t arg_space = 3 * sizeof(uintptr_t);
    stack_top = uintptr_align_down(stack_top - arg_space, ABI_STACK_ALIGNMENT);

    // Update thread's context
    thread->context.sp = stack_top;
    thread->context.ra = (uintptr_t)thread_trampoline;
    thread->context.sstatus = CSR_SSTATUS_SIE | CSR_SSTATUS_SUM;

    // kernel_stack_top = stack_top;
#ifdef DEBUG
    puts("== INIT THREAD ==");
    dprintk("%pT", thread, debug_get_stack_pointer());
    puts("=================");
#endif
    return EOK;
}

/** Create a new thread.
 *
 * The thread is automatically placed into the queue of ready threads.
 *
 * This function allocates space for both stack and the thread_t structure
 * (hence the double <code>**</code> in <code>thread_out</code>).
 *
 * This thread will use the same address space as the current one.
 *
 * @param thread_out Where to place the initialized thread_t structure.
 * @param entry Thread entry function.
 * @param data Data for the entry function.
 * @param flags Flags (unused).
 * @param name Thread name (for debugging purposes).
 * @return Error code.
 * @retval EOK Thread was created and started (added to ready queue).
 * @retval ENOMEM Not enough memory to complete the operation.
 * @retval EINVAL Invalid flags (unused).
 */
errno_t thread_create(thread_t** thread_out, thread_entry_func_t entry, void* data, unsigned int flags, const char* name) {
    if (thread_out == NULL || entry == NULL)
        return EINVAL;

    errno_t err;
    thread_t* thread;

    // Initialize the thread structure
    err = thread_structure_init(&thread, name, entry, data, false, 0);
    if (err != EOK)
        return err;

    // Initialize the thread's stack
    err = stack_init(thread);
    if (err != EOK) {
        free_thread_resource(thread);
        return err;
    }

    *thread_out = thread; // Update caller's thread
    scheduler_add_ready_thread(thread); // Schedule thread to run
    return EOK;
}

/** Create a new thread with new address space.
 *
 * The thread is automatically placed into the queue of ready threads.
 *
 * This function allocates space for both stack and the thread_t structure
 * (hence the double <code>**</code> in <code>thread_out</code>).
 *
 * @param thread_out Where to place the initialized thread_t structure.
 * @param entry Thread entry function.
 * @param data Data for the entry function.
 * @param flags Flags (unused).
 * @param name Thread name (for debugging purposes).
 * @param as_size Address space size, aligned at page size (0 is correct though not very useful).
 * @return Error code.
 * @retval EOK Thread was created and started (added to ready queue).
 * @retval ENOMEM Not enough memory to complete the operation.
 * @retval EINVAL Invalid flags (unused).
 */
errno_t thread_create_new_as(thread_t** thread_out, thread_entry_func_t entry, void* data, unsigned int flags, const char* name, size_t as_size) {
    if (thread_out == NULL || entry == NULL)
        return EINVAL;

    errno_t err;
    thread_t* thread;

    // Initialize the thread structure
    err = thread_structure_init(&thread, name, entry, data, true, as_size);
    if (err != EOK)
        return err;

    // Initialize the thread's stack
    err = stack_init(thread);
    if (err != EOK) {
        free_thread_resource(thread);
        return err;
    }

    *thread_out = thread; // Update caller's thread before scheduling
    // nezapomenout odkomentovat
    scheduler_add_ready_thread(thread); // Schedule thread to run
    return EOK;
}

/** Return information about currently executing thread.
 *
 * @retval NULL When no thread was started yet.
 */
thread_t* thread_get_current(void) {
    return running_thread;
}

/** Yield the processor. */
void thread_yield(void) {
    // Leave the state as RUNNING, thread_switch_to will handle it
    bool sip = interrupts_disable();
    scheduler_schedule_next();
    interrupts_restore(sip);
}

/** Current thread stops execution and is not scheduled until woken up. */
void thread_suspend(void) {
    bool sip = interrupts_disable();
    running_thread->state = THREAD_STATE_WAITING;
    scheduler_schedule_next();
    interrupts_restore(sip);
}

/** Terminate currently running thread.
 *
 * Thread can (normally) terminate in two ways: by returning from the entry
 * function or by calling this function. The parameter to this function then
 * has the same meaning as the return value from the entry function.
 *
 * Note that this function never returns.
 *
 * @param retval Data to return in thread_join.
 */
void thread_finish(void* retval) {
    if (running_thread == NULL) {
        panic("thread_finish called with no running thread");
    }

    running_thread->retval = retval;
    running_thread->state = THREAD_STATE_FINISHED;
    sem_post(&running_thread->finished_sem);

    scheduler_schedule_next();
    panic("scheduler_schedule_next returned in thread_finish");
}

/** Tells if a thread finished its execution.
 *
 * Thread finished the execution either when it returned from the entry
 * function, called thread_finish() or was already killed.
 *
 * In other words, when this function returns true, thread_join() should
 * return immediately (it is not required but it is a natural consequence
 * of the above).
 *
 * This function may not be called when thread_join() was already called
 * on the thread in question (because the thread pointer by that time will
 * not be valid).
 *
 * @param thread Thread in question.
 */

bool thread_has_finished(thread_t* thread) {
    if (thread == NULL)
        return true;
    return (thread->state == THREAD_STATE_FINISHED)
            || (thread->state == THREAD_STATE_KILLED);
    return false;
}

/** Wakes-up existing thread.
 *
 * Note that waking-up a running (or ready) thread has no effect (i.e. the
 * function shall not count wake-ups and suspends).
 *
 * Note that waking-up a thread does not mean that it will immediatelly start
 * executing.
 *
 * @param thread Thread to wake-up.
 * @return Error code.
 * @retval EOK Thread was woken-up (or was already ready/running).
 * @retval EEXITED Thread already finished its execution.
 */
errno_t thread_wakeup(thread_t* thread) {
    bool sip = interrupts_disable();
    if (thread_has_finished(thread)) {
        interrupts_restore(sip);
        return EEXITED;
    }

    if (thread->state == THREAD_STATE_READY || thread->state == THREAD_STATE_RUNNING) {
        interrupts_restore(sip);
        return EOK;
    }

    /**thread has state set to THREAD_STATE_WAITING
     * so its not in queue
     */
    scheduler_add_ready_thread(thread);
    interrupts_restore(sip);
    return EOK;
}

inline static void free_thread_resource(thread_t* thread) {
    if (thread->stack) {
        if (thread->on_heap)
            kfree((void*)thread->stack);
        else
            frame_free(1, thread->stack);
        thread->stack = 0;
    }
    thread->as->thread_owner_count--;
    if (thread->as->thread_owner_count == 0) {
        as_destroy(thread->as);
    }
    sem_destroy(&thread->finished_sem);
    kfree(thread);
}

inline static void write_back_return_value(thread_t* thread, void** retval) {
    if (thread->retval == NULL)
        return;
    *retval = thread->retval;
}

inline static void passive_wait(thread_t* thread) __attribute__((unused));
inline static void busy_wait(thread_t* thread);

inline static void passive_wait(thread_t* thread) {
    sem_wait(&thread->finished_sem);
}

inline static void busy_wait(thread_t* thread) {
    while (thread->state != THREAD_STATE_FINISHED
            && thread->state != THREAD_STATE_KILLED) {
        thread_yield();
    }
}

inline static void wait_on_thread(thread_t* thread) {
    // passive_wait(thread);
    bool sip = interrupts_disable(); // Store previous sip
    interrupts_restore(true); // Enable all interrupts (mainly for SEIE)
    busy_wait(thread);
    interrupts_restore(sip); // Restore original sip
}

/** Joins another thread (waits for it to terminate).
 *
 * Calling thread_join blocks until the thread we are joining
 * (i.e. the parameter) terminates (either by being killed, finishing its
 * entry function or calling thread_finish). It is not allowed to join the
 * same thread from two places, where possible (see below) this should be
 * detected and signalled via EBUSY return value.
 *
 * After thread_join returns, all pointers to the joined thread (i.e., to the
 * thread_t structure given as parameter) are considered invalid and should
 * not be used (including, but not limited to, calls to thread_finish,
 * thread_join or thread_kill).
 *
 * Note that thread_create is an allocation function (like kmalloc) while
 * thread_join is somewhat a deallocation function (like kfree). As with kfree,
 * it does not make sense to call thread_join twice or use the pointer in any
 * way after return as it is no longer valid.
 *
 * Implementation note: thread_join must release all memory allocated for the
 * joined thread (assuming a successful join). While it is possible to release
 * the thread stack earlier, the rest of the structure must remain valid until
 * a call to thread_join. For example, thread_kill can release the stack of
 * the killed thread because the thread no longer executes but releasing the
 * stack inside thread_finish is not directly possible as the clean-up function
 * still needs to use the stack (it would be possible to delegate the job to
 * a special clean-up thread so that the stack is released as soon as possible
 * but postponing the stack release to thread_join is a typical choice).
 *
 * Note that <code>retval</code> could be <code>NULL</code> if the caller
 * is not interested in the returned value.
 *
 * @param thread Thread to wait for.
 * @param retval Where to place the value returned from thread_finish.
 * @return Error code.
 * @retval EOK Thread was joined.
 * @retval EBUSY Some other thread is already joining this one.
 * @retval EINVAL The thread to join is invalid (including NULL and self).
 * @retval EKILLED Thread was killed.
 */
errno_t thread_join(thread_t* thread, void** retval) {
    if (thread == NULL || thread == running_thread)
        return EINVAL;

    bool sip = interrupts_disable();
    // Check for two concurrent joins
    if (thread->is_joined) {
        interrupts_restore(sip);
        return EBUSY;
    }
    thread->is_joined = true;
    interrupts_restore(sip);

    wait_on_thread(thread);

    errno_t err = thread->state == THREAD_STATE_KILLED
            ? EKILLED
            : EOK;

    write_back_return_value(thread, retval);
    free_thread_resource(thread);
    return err;
}

/** Switch CPU context to a different thread.
 *
 * Note that this function must work even if there is no current thread
 * (i.e. for the very first context switch in the system).
 *
 * @param thread Thread to switch to.
 */
void thread_switch_to(thread_t* thread) {
    context_t* curr_context = running_thread == NULL
            ? &(context_t) {} // dummy context for the very first switch
            : &running_thread->context;

    if (running_thread != NULL && running_thread->state == THREAD_STATE_RUNNING) {
        running_thread->state = THREAD_STATE_READY;
        scheduler_add_ready_thread(running_thread);
    }

    bool needs_shootdown = false;
    as_prepare_for_switch(thread->as, &needs_shootdown);
    (void)needs_shootdown;

    if (running_thread->as != thread->as)
        sv32_set_satp_tlb_shootdown(thread->as->satp);

    running_thread = thread;
    thread->state = THREAD_STATE_RUNNING;
    cpu_switch_context(curr_context, &thread->context);
}

/** Get address space of given thread. */
as_t* thread_get_as(thread_t* thread) {
    return thread->as;
}

/** Kills given thread.
 *
 * Note that this function shall work for any existing thread, including
 * currently running one.
 *
 * Joining a killed thread results in EKILLED return value from thread_join.
 *
 * @param thread Thread to kill.
 * @return Error code.
 * @retval EOK Thread was killed.
 * @retval EEXITED Thread already finished its execution.
 */
errno_t thread_kill(thread_t* thread) {
    if (thread == NULL)
        return EINVAL;
    bool sip = interrupts_disable();
    switch (thread->state) {
    case THREAD_STATE_FINISHED:
        interrupts_restore(sip);
        return EEXITED;
    case THREAD_STATE_WAITING:
        thread->state = THREAD_STATE_KILLED;
        break;
    case THREAD_STATE_READY:
        thread->state = THREAD_STATE_KILLED;
        scheduler_remove_thread(thread);
        break;
    case THREAD_STATE_RUNNING:
        thread->state = THREAD_STATE_KILLED;
        thread_yield();
        break;
    case THREAD_STATE_KILLED:
        break;
    default:
        panic("unexpected thread state in thread_kill");
    }
    interrupts_restore(sip);

    return EOK;
}
