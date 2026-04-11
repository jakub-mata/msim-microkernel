#include <lib/print.h>
#include <lib/string.h>

/** Mimics strncpy of the standard library.
 *
 * Copies n amount of characters from the src string to
 * the dest string.
 *
 * No null final delimeter is set - the responsibility is
 * left to the caller.
 */
char* strncpy(char* dest, const char* src, size_t n) {
    if (dest == NULL || src == NULL)
        return NULL;
    for (size_t i = 0; i < n; ++i) {
        if (src == NULL || dest == NULL)
            return NULL;
        *dest = *src;
        ++dest;
        ++src;
    }
    return ++dest;
}

void strmaxcpy(char* dest, const char* src, size_t max) {
    size_t idx = 0;
    do {
        if (idx == max) {
            return;
        }
        dest[idx] = src[idx];
    } while (src[idx++] != '\0');
}

/* Computes the length of a string. */
size_t strlen(const char* str) {
    if (str == NULL)
        return 0;
    size_t i = 0;
    while (*str++ != '\0')
        ++i;
    return i;
}

bool strcmp(const char* first, const char* second, size_t length) {
    for (size_t idx = 0; idx < length; ++idx) {
        if (*first != *second) {
            return false;
        }
        if (*first == '\0') {
            break;
        }
        first++;
        second++;
    }
    return true;
}

void* memcpy(void* dest, const void* src, size_t n) {
    if (dest == NULL || src == NULL) {
        return NULL;
    }
    char* d = (char*)dest;
    const char* s = (const char*)src;
    for (size_t i = 0; i < n; ++i) {
        d[i] = s[i];
    }
    return dest;
}