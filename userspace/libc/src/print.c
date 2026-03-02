// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <np/syscall.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>

/** Print single character to console.
 *
 * @param c Character to print.
 * @return Character written as an unsigned char cast to an int.
 */
int putchar(int c) {
    // TODO: actually print the character: either via syscall or
    // via mapping printer to some user-accessible address
    __SYSCALL1(SYSCALL_PUTCHAR, (uintptr_t)c);
    return (unsigned char)c;
}

static inline void out(char c) {
    putchar(c);
}

/** Prints the given string to console, terminating it with a newline.
 *
 * @param str String to print.
 * @return Number of printed characters.
 */
int puts(const char* str) {
    int count = 1; // For new-line
    while (*str != 0) {
        putchar(*str);
        str++;
        count++;
    }
    putchar('\n');
    return count;
}

// CONSTANTS
#define MAX_INT_ORDER 20 // enough to cover 64-bit int
const int MIN_INT = -2147483648;

// PARSER FLAGS
static bool precede_zero = false;

static bool str_is_empty(const char* str) {
    if (str == NULL)
        return true;
    return *str == '\0';
}

static void handle_null() {
    putchar('(');
    putchar('n');
    putchar('u');
    putchar('l');
    putchar('l');
    putchar(')');
}

static void print_prefix(char c, int amount) {
    for (int i = 0; i < amount; ++i)
        putchar(c);
}

static char map_digit_to_char_lowercase(int v) {
    return 'a' + (v - 10);
}

static char map_digit_to_char_uppercase(int v) {
    return 'A' + (v - 10);
}

static char map_digit_to_char(int v, bool to_uppercase) {
    if (v < 10) {
        return '0' + v;
    }
    return to_uppercase ? map_digit_to_char_uppercase(v) : map_digit_to_char_lowercase(v);
}
/* Collects digits of a number into a buffer. The size of the buffer is determined
 * by the caller and he is responsible for overflows.
 * @param buffer: the buffer to fill
 * @param value: the numeric unsigned value. The caller is responsible for handling
 * negative values separately.
 * @returns the number of digits collected
 */
static int collect_digits_to_buffer(char* buffer, unsigned value) {
    int i = 0;
    while (value > 0) {
        int digit = (int)(value % 10);
        buffer[i++] = '0' + digit;
        value /= 10;
    }
    return i;
}

/* Prints digits of an unsigned int value.
 * @param value: the value to print
 */
static void print_unsigned(unsigned value) {
    if (value == 0) {
        putchar('0');
        return;
    }
    /* collect digits in a buffer */
    char buffer[MAX_INT_ORDER];
    int num_of_digits = collect_digits_to_buffer(buffer, (unsigned)value);
    /* output buffer */
    while (--num_of_digits >= 0)
        putchar(buffer[num_of_digits]);
}

/**
 * Prints int interpreted in base 10. This is an implementation, use 'print_int'
 * for comfort.
 */
static void print_base_10(int value) {
    /* handle negative values */
    if (value < 0) {
        if (value == MIN_INT) { // would overflow
            const char* s = "-2147483648";
            while (*s)
                out(*s++);
            return;
        }
        putchar('-');
        value = -value;
    }
    print_unsigned((unsigned)value);
}

/**
 * Prints int interpreted in base 16 (hexadecimal). This is an implementation,
 * use 'print_int' for comfort.
 */
static void print_hex(int value, int is_uppercase) {
    if (value == 0) {
        if (precede_zero)
            print_prefix('0', 2 * sizeof(int) - 1);
        putchar('0');
        return;
    }
    unsigned int u = (unsigned int)value;
    char buffer[sizeof(int) * 2];
    int i = 0;
    while (u > 0) {
        int digit = u & 0xF;
        buffer[i++] = map_digit_to_char(digit, is_uppercase);
        u >>= 4;
    }
    if (precede_zero)
        print_prefix('0', 2 * sizeof(int) - i);
    while (--i >= 0)
        putchar(buffer[i]);
}

/**
 * Prints an int.
 * @param value: the value to print
 * @param base: the base to be interpreted. Currrenly only base 10 and 16 are supported.
 * @param is_uppercase: if base > 10 && digit >= 10, use uppercase letters for digits.
 */
static void print_int(int value, unsigned base, int is_uppercase) {
    assert(base == 10 || base == 16);
    if (base == 10) {
        return print_base_10(value);
    }
    return print_hex(value, is_uppercase);
}
/**
 * Prints a pointer value in hexadecimal. Assumes sizeof(long) == sizeof(void *).
 * @param p: pointer to print
 * @param with_0x: print with 0x in front
 */
static void print_pointer(void* p, bool with_0x) {
    if (p == NULL) {
        printf("%s", "(nil)");
        return;
    }
    if (with_0x) {
        putchar('0');
        putchar('x');
    }

    print_int((int)p, 16, false);
}

static int handle_formatted_argument(char* next, va_list* arg_list) {
    switch (*next) {
    case '%':
        putchar('%');
        return 1;
    case '0':
        // prepad with zeros
        ++next;
        if (*next == '\0') {
            putchar('%');
            putchar('0');
            return 2;
        }
        if ((*next != 'x') && (*next != 'X')) {
            putchar('%');
            putchar('0');
            putchar(*next);
            return 2;
        }
        precede_zero = true;
        int consumed = handle_formatted_argument(next, arg_list);
        precede_zero = false;
        return ++consumed;
    case 'd':
        print_int(va_arg(*arg_list, int), 10, false);
        return 1;
    case 'x':
        print_int(va_arg(*arg_list, int), 16, false);
        return 1;
    case 'X':
        print_int(va_arg(*arg_list, int), 16, true);
        return 1;
    case 'u':
        print_unsigned(va_arg(*arg_list, unsigned));
        return 1;
    case 'c':
        putchar(va_arg(*arg_list, int));
        return 1;
    case 's':
        char* c = va_arg(*arg_list, char*);
        if (c == NULL) {
            handle_null();
            return 1;
        }
        while (*c != '\0') {
            putchar(*c);
            c++;
        }
        return 1;
    case 'p': {
        print_pointer(va_arg(*arg_list, void*), true);
        return 1;
    }
    default:
        putchar('%');
        putchar(*next);
        return 1;
    }
}

/** Prints the given formatted string to console.
 *
 * @param format printf-style formatting string.
 * @return Number of printed characters.
 */
int printf(const char* format, ...) {
    if (str_is_empty(format)) {
        return 0;
    }
    int printed = 0;
    va_list arg_list;
    va_start(arg_list, format);

    for (const char* next = format; *next != '\0'; ++next) {
        if (*next == '%') {
            ++next;
            printed += handle_formatted_argument((char*)next, &arg_list);
        } else {
            putchar(*next);
            printed++;
        }
    }

    va_end(arg_list);
    return printed;
}