// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <np/fs.h>
#include <np/mqueue.h>
#include <np/proc.h>
#include <np/utest.h>

#define QUEUE FOURCC("data")

/*
 * Check that using the blocking version of `mq_recv` works.
 *
 * This test spawns a worker and immediately waits for it to send data via the
 * queue.
 */

int main(void) {
    int err = mq_lookup_or_create(QUEUE, 16, sizeof(int));
    utest_assert(err == 0, "failed to create queue");

    uint16_t ino;
    err = fs_lookup("worker.bin", &ino);
    utest_assert(err == 0, "worker.bin not found");

    pid_t worker_pid;
    err = process_spawn(ino, &worker_pid);
    utest_assert(err == 0, "failed to spawn worker");

    int sum = 0;

    while (1) {
        int val;
        size_t size;
        err = mq_recv_blocking(QUEUE, &val, &size);
        utest_assert(err == 0, "failed to receive message");

        if (val == -1) {
            break;
        }

        utest_assert(size == sizeof(int), "invalid size");
        sum += val;
    }

    int exit_code;
    err = process_wait(worker_pid, &exit_code);
    utest_assert(err == 0, "failed to wait for worker");
    utest_assert(exit_code == 0, "worker exited with non-zero status");

    utest_assert_fmt(sum == 26, "invalid sum: got %d, expected 26", sum);

    err = mq_destroy(QUEUE);
    utest_assert(err == 0, "failed to destroy queue");

    utest_passed();

    return 0;
}
