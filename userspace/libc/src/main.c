// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <assert.h>
#include <stdlib.h>

extern int main(void);
extern void __main(void);

/** First C code running in userspace. */
void __main() {
    int ret = main();
    exit(ret);

    assert(0 && "unreachable code");
}
