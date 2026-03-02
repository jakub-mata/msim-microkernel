// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <debug.h>
#include <drivers/csr.h>
#include <drivers/machine.h>
#include <drivers/sv32.h>
#include <errno.h>
#include <exc.h>
#include <lib/print.h>
#include <mm/as.h>
#include <proc/scheduler.h>
#include <proc/thread.h>

static inline bool is_page_fault(exc_context_t* exc_context);
static void handle_page_fault(exc_context_t* exc_context);

/** Handles general exception.
 *
 * The function receives a pointer to an exception context, which
 * represents a snapshot of CPU and (some) CSRs at the
 * time of the exception occurring.
 */
void handle_exception_general(exc_context_t* exc_context) {
    // dprintk("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
    // dprintk("EXC scause=%d stval=%p\n", exc_context->scause, exc_context->stval);
    // dprintk("SUM=%d\n", is_sstatus_sum_set());
    // dprintk("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
    if (csr_scause_is_interrupt_pending(exc_context->scause) == RV_INTERRUPT_BIT) {
        switch (exc_context->scause) {
        case EXC_CODE_STI: // Timer interrupt
            scheduler_schedule_next();
            break;
        default:
            machine_enter_debugger();
            break;
        }
    } else if (exc_context->scause == EXC_CODE_ECALL_U) {
        // System call from user mode
        handle_syscall(exc_context);
    } else if (is_page_fault(exc_context)) {
        handle_page_fault(exc_context);
    } else {
        // Illegal instruction or other exception - kill the user thread
        thread_t* current = thread_get_current();
        if (current != NULL && current->as != NULL) {
            // User thread did something illegal, kill it
            dprintk("User thread caused exception %d, killing\n", exc_context->scause);
            thread_kill(current);
        } else {
            machine_enter_debugger();
        }
    }
}

static inline bool is_page_fault(exc_context_t* exc_context) {
    unative_t cause = exc_context->scause;
    return cause == EXC_CODE_INSTRUCTION_PAGE_FAULT || cause == EXC_CODE_LOAD_PAGE_FAULT || cause == EXC_CODE_STORE_PAGE_FAULT;
}

static inline bool is_sstatus_sum_set(void) {
    unative_t sstatus;
    // Read the sstatus CSR into the variable
    __asm__ volatile("csrr %0, sstatus" : "=r"(sstatus));

    // Check bit 18 (0x40000)
    // 1 << 18 = 262144 = 0x40000
    return (sstatus & 0x40000) != 0;
}

static inline void skip_instruction(exc_context_t* exc_context) {
    exc_context->sepc += 4;
}

static void handle_page_fault(exc_context_t* exc_context) {
    thread_t* current_thread = thread_get_current();
    if (current_thread == NULL || current_thread->as == NULL) {
        // Page fault in kernel context or for a thread without an address space is a bug.
        printk("Page fault in kernel or invalid thread context.\n");
        machine_enter_debugger();
        return;
    }

    unative_t faulting_address = exc_context->stval;
    dprintk("Handling page fault at %p\n", faulting_address);
    uint8_t flags = PTE_V | PTE_U | PTE_R | PTE_W | PTE_X;
    errno_t err = as_try_map(current_thread->as, faulting_address, flags);
    switch (err) {
    case EINVAL:
        dprintk("Invalid arguments. Entering debugger.\n", faulting_address);
        machine_enter_debugger();
        break;
    case EFAULT:
        if (current_thread->in_syscall) {
            dprintk("Page fault in syscall at %p, returning error.\n", faulting_address);
            current_thread->syscall_failed = true;
            // current_thread->in_syscall = false;
            skip_instruction(exc_context);
            return;
        }

        dprintk("Accessing out-of-reach page at %p, terminating thread.\n", faulting_address);
        skip_instruction(exc_context);
        err = thread_kill(current_thread);
        if (err != EOK)
            machine_enter_debugger();
        break;
    case ENOMEM:
        dprintk("Failed to allocate page - out of memory. Address %p. Terminating thread %s to release resources.\n", faulting_address, current_thread->name);
        skip_instruction(exc_context);
        err = thread_kill(current_thread);
        if (err != EOK) {
            machine_enter_debugger();
        }
        break;
    case EOK:
        dprintk("Successfully mapped required page for %p of thread %s.\n", faulting_address, current_thread->name);
        break;
    default:
        dprintk("Unknown error response from as_try_map. Entering debugger.\n");
        machine_enter_debugger();
        break;
    }
}
