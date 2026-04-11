#ifndef _STRING_H
#define _STRING_H

#include <errno.h>
#include <types.h>

/** Mimics strncpy of the standard library.
 *
 * Copies n amount of characters from the src string to
 * the dest string.
 *
 * No null final delimeter is set - the responsibility is
 * left to the caller.
 */
char* strncpy(char* dest, const char* src, size_t n);

void strmaxcpy(char* dest, const char* src, size_t max);

/* Computes the length of a string. */
size_t strlen(const char* str);

bool strcmp(const char* first, const char* second, size_t length);

void* memcpy(void* dest, const void* src, size_t n);
#endif