// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <np/fs.h>
#include <np/proc.h>
#include <np/utest.h>

/*
 * Check that waiting for a process from userspace works.
 *
 * This test spawns itself once and waits for it to complete.
 */

int main(void) {
    utest_start("process/wait");

    puts("[INIT] Hello!");

    uint16_t app_ino;
    int err = fs_lookup("sad_exit.bin", &app_ino);
    utest_assert(err == 0, "fs_lookup failed");

    pid_t pid;
    err = process_spawn(app_ino, &pid);
    utest_assert(err == 0, "process_spawn failed");

    int status;
    err = process_wait(pid, &status);
    utest_assert(err == 0, "process_wait failed");
    utest_assert(status == 1, "process_wait returned other status");

    utest_passed();

    return 0;
}
