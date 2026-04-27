// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Charles University

#include <np/fs.h>
#include <np/syscall.h>
#include <stddef.h>

/** Look up a file by path and return its inode number.
 *
 * Searches for a file in the root directory and returns its inode number.
 *
 * @param path File path (relative to root directory)
 * @return Inode number on success
 *         Negative error code on failure
 */
int fs_lookup(const char* path, uint16_t* out_ino) {
    if (path == NULL || out_ino == NULL) {
        return -1;
    }

    int ino = __SYSCALL1(SYSCALL_FS_LOOKUP, (unative_t)path);
    if (ino <= 0) {
        return -1;
    }
    *out_ino = (uint16_t)ino;
    return 0;
}
