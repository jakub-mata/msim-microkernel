// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <np/utest.h>

/**
 * Check that spawning a process works and correctly returns the exit code.
 */

int main(void) {
    utest_start("process/spawn");

    puts("[INIT] Hello!");

    return 42;
}
