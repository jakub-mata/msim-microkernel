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

static inline const char** skip_leading_slashes(const char** path) {
    while (**path == '/') {
        (*path)++;
    }
    return path;
}

/** Returns next directory or final file of filepath, null terminated
 *
 *  out_path contains the rest of the path (without the returned value)
 */
static char* subtract_filepath(const char** out_path) {
    out_path = skip_leading_slashes(out_path);
    if (**out_path == '\0') {
        dprintk("Invalid arguments. Only leading slashes.\n");
        return NULL;
    }

    int slash_index = find_slash_index(*out_path);

    // path contains only filename
    if (slash_index == -1) {
        char* filename = kmalloc(strlen(*out_path) + 1);
        strncpy(filename, *out_path, strlen(*out_path));
        filename[strlen(*out_path)] = '\0';
        *out_path = *out_path + strlen(filename);
        return filename;
    }

    char* dirname = (char*)kmalloc(slash_index + 1);
    memcpy(dirname, *out_path, slash_index);
    dirname[slash_index] = '\0';

    *out_path = *out_path + slash_index + 1;
    return dirname;
}

static errno_t traverse_directory(minixfs_t* fs, const char* path, uint16_t* out_ino, char** filename) {
    const char* remaining_path = path;
    uint16_t dir_ino = MINIX_ROOT_INO;
    char* next_name = subtract_filepath(&remaining_path);

    while (*remaining_path != '\0') {
        uint16_t next_ino;
        errno_t err = minixfs_lookup(minixfs_get_current(), dir_ino, next_name, &next_ino);
        if (err != EOK) {
            kfree(next_name);
            return err;
        }
        dir_ino = next_ino;
        kfree(next_name);
        next_name = subtract_filepath(&remaining_path);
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
        return -1;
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