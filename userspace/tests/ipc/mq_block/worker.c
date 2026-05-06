// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <np/mqueue.h>

#define QUEUE FOURCC("data")

static const int values[] = { 3, 1, 4, 5, 6, 7, -1 };

int main(void) {
    for (int i = 0; i < (int)(sizeof(values) / sizeof(values[0])); i++) {
        mq_send(QUEUE, &values[i], sizeof(int));
    }

    return 0;
}
