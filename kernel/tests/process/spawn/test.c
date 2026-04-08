// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

/*
 * Check that process_spawn correctly spawns a process and reports its exit
 * code.
 */

#include <fs/minix.h>
#include <ktest.h>
#include <ktest/thread.h>
#include <proc/process.h>

void kernel_test(void) {
    ktest_start("process/spawn");

    minixfs_mount(minixfs_get_current());

    uint16_t ino;
    errno_t err = minixfs_lookup(minixfs_get_current(), MINIX_ROOT_INO, INIT_PROCESS_NAME, &ino);
    ktest_assert_errno(err, "minixfs_lookup");

    process_t* proc;
    err = process_spawn(&proc, ino);
    ktest_assert_errno(err, "process_spawn");

    int exit_status;
    err = process_join(proc, &exit_status);
    ktest_assert_errno(err, "process_join");
    ktest_assert(exit_status == 42, "unexpected exit code %d", exit_status);

    minixfs_unmount(minixfs_get_current());
    ktest_passed();
}
