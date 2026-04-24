#include <errno.h>
#include <fs/minix.h>
#include <lib/print.h>
#include <lib/string.h>
#include <mm/heap.h>

static inline int find_slash_index(const char* path) {
    panic_if(path == NULL, "Invalid arguments");
    for (int i = 0; path[i] != '\0'; ++i) {
        if (path[i] == '/') {
            return i;
        }
    }
    return -1;
}

/** Returns next directory of filepath, null terminated
 *
 *  If path contains only filename, returns NULL.
 *  out_path contains the rest of the path (without the returned value)
 */
static char* subtract_filepath(const char* path, char** out_path) {
    int slash_index = find_slash_index(path);

    // path contains only filename
    if (slash_index == -1) {
        *out_path = (char*)path;
        return NULL;
    }

    char* filename = (char*)kmalloc(slash_index + 1);
    memcpy(filename, path, slash_index);
    filename[slash_index] = '\0';

    *out_path = (char*)path + slash_index + 1;
    return filename;
}

inline static errno_t traverse_directory(minixfs_t* fs, const char* path, uint16_t* out_ino, char** filename) {
    char* remaining_path = (char*)path;
    uint16_t dir_ino = MINIX_ROOT_INO;
    char* next_name = subtract_filepath(remaining_path, &remaining_path);

    while (next_name != NULL) {
        uint16_t next_ino;
        errno_t err = minixfs_lookup(minixfs_get_current(), dir_ino, next_name, &next_ino);
        if (err != EOK) {
            return err;
        }
        dir_ino = next_ino;
        kfree(next_name);
        next_name = subtract_filepath(remaining_path, &remaining_path);
    }

    *filename = next_name;
    *out_ino = dir_ino;
    return EOK;
}

static int sys_fs_lookup(const char* path) {
    if (path == NULL) {
        dprintk("Invalid arguments.\n");
        return -1;
    }

    minixfs_t* fs = minixfs_get_current();
    if (fs == NULL) {
        dprintk("No filesystem mounted.\n");
        return -1;
    }

    char* filename;
    uint16_t dir_ino;
    errno_t err = traverse_directory(fs, path, &dir_ino, &filename);
    if (err != EOK) {
        return err;
    }

    uint16_t filename_ino;
    err = minixfs_lookup(fs, dir_ino, filename, &filename_ino);
    kfree(filename);
    if (err != EOK) {
        dprintk("File not found.\n");
        return -1;
    }

    return filename_ino;
}