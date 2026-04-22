// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <np/fs.h>
#include <np/proc.h>
#include <np/utest.h>

/*
 * Check that spawning a process from userspace works.
 *
 * This test spawns itself.
 */

int main(void) {
    utest_start("process/uspawn");

    puts("[INIT] Hello!");

    uint16_t app_ino;
    int err = fs_lookup("init.bin", &app_ino);
    utest_assert(err == 0, "fs_lookup failed");

    pid_t pid;
    err = process_spawn(app_ino, &pid);
    utest_assert(err == 0, "process_spawn failed");

    // This should be enough time for two runs of this process to complete since
    // we do not have spawn.
    // Because this is dependent on the speed of MSIM, feel free to adjust this
    // value to avoid false failures due to OOM errors.
    utest_spin(10000);

    utest_passed();

    return 0;
}
