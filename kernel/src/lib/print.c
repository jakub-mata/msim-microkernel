// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <adt/list.h>
#include <debug.h>
#include <drivers/printer.h>
#include <lib/print.h>
#include <lib/stdarg.h>
#include <mm/heap.h>
#include <proc/thread.h>
#include <types.h>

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
    printer_putchar('(');
    printer_putchar('n');
    printer_putchar('u');
    printer_putchar('l');
    printer_putchar('l');
    printer_putchar(')');
}

static void print_empty_list() {
    printer_putchar('e');
    printer_putchar('m');
    printer_putchar('p');
    printer_putchar('t');
    printer_putchar('y');
}

static void print_prefix(char c, int amount) {
    for (int i = 0; i < amount; ++i)
        printer_putchar(c);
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
        printer_putchar('0');
        return;
    }
    /* collect digits in a buffer */
    char buffer[MAX_INT_ORDER];
    int num_of_digits = collect_digits_to_buffer(buffer, (unsigned)value);
    /* output buffer */
    while (--num_of_digits >= 0)
        printer_putchar(buffer[num_of_digits]);
}

/**
 * Prints int interpreted in base 10. This is an implementation, use 'print_int'
 * for comfort.
 */
static void print_base_10(int value) {
    /* handle negative values */
    if (value < 0) {
        if (value == MIN_INT) { // would overflow
            printk("%s", "-2147483648");
            return;
        }
        printer_putchar('-');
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
        printer_putchar('0');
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
        printer_putchar(buffer[i]);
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
        printk("%s", "(nil)");
        return;
    }
    if (with_0x) {
        printer_putchar('0');
        printer_putchar('x');
    }

    print_int((int)p, 16, false);
}

static int get_list_length(list_t* list) {
    int count = 0;
    if (list->head.next == NULL) {
        return count;
    }
    link_t* link = list->head.next;
    while (link != &(list)->head) {
        count++;
        link = link->next;
    }
    return count;
}

static void print_list_links_generic(list_t* list) {
    printer_putchar('[');
    int count = get_list_length(list);
    if (count == 0) {
        print_empty_list();
        printer_putchar(']');
        return;
    }
    print_int(count, 10, false);
    printer_putchar(':');
    printer_putchar(' ');
    link_t* link = list->head.next;
    bool first = true;
    while (link != &list->head) {
        if (!first) {
            printer_putchar('-');
        }
        print_pointer((void*)link, true);
        first = false;
        link = link->next;
    }
    printer_putchar(']');
}

static void print_header_attr(heap_header_t* header) {
    printk("\nMagic:\t%x\n", header->magic);
    printk("Size: \t%u\n", header->size);
    header->is_free
            ? puts("Free: \tTrue")
            : puts("Free: \tFalse");
    printk("Prev: \t%x\n", header->link.prev);
    printk("Next: \t%x\n", header->link.next);
}

static void print_thread_context(context_t* context) {
    puts("\tContext: {");
    printk("\t\tsp: %x\n", context->sp);
    puts("\t\t...");
    puts("\t}");
}

static void print_thread_attributes(thread_t* thread) {
    printk("\tName: %s\n", thread->name);
    printk("\tEntry function: %x\n", (uint32_t*)thread->entry_func);
    print_thread_context(&thread->context);
}

/* Prints instructions inside the given function and returns back.

 * @param amount: the amount of instructions to print. Set to WHOLE_FUNCTION
 * if you wish to print the whole body.
 * @param func_pointer: the pointer to the function
 */
static void print_function_instructions(void* func_pointer, int amount) {
    int32_t* curr_inst_p = (int32_t*)func_pointer; // RISC-V instruction are fixed-length 32 bits wide
    precede_zero = true;
    for (int i = 0; i < amount; ++i) {
        if (i > 0)
            printer_putchar(' ');
        print_int(*curr_inst_p, 16, false);
        ++curr_inst_p;
    }
    precede_zero = false;
}

static int handle_formatted_argument(char* next, va_list* arg_list) {
    switch (*next) {
    case '%':
        printer_putchar('%');
        return 1;
    case '0':
        // prepad with zeros
        ++next;
        if (*next == '\0') {
            printer_putchar('%');
            printer_putchar('0');
            return 2;
        }
        if ((*next != 'x') && (*next != 'X')) {
            printer_putchar('%');
            printer_putchar('0');
            printer_putchar(*next);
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
        printer_putchar(va_arg(*arg_list, int));
        return 1;
    case 's':
        char* c = va_arg(*arg_list, char*);
        if (c == NULL) {
            handle_null();
            return 1;
        }
        while (*c != '\0') {
            printer_putchar(*c);
            c++;
        }
        return 1;
    case 'p':
        ++next;
        switch (*next) {
        case 'L':
            list_t* lst = va_arg(*arg_list, list_t*);
            print_pointer((void*)lst, true);
            print_list_links_generic(lst);
            return 2;
        case 'F':
            void* func_pointer = va_arg(*arg_list, void*);
            print_pointer(func_pointer, true);
            printer_putchar('[');
            print_function_instructions(func_pointer, 4);
            printer_putchar(']');
            return 2;
        case 'H':
            heap_header_t* header_p = va_arg(*arg_list, heap_header_t*);
            print_pointer((void*)header_p, true);
            printer_putchar('{');
            print_header_attr(header_p);
            printer_putchar('}');
            printer_putchar('\n');
            return 2;
        case 'T':
            thread_t* thread_p = va_arg(*arg_list, thread_t*);
            puts("Thread: {");
            print_thread_attributes(thread_p);
            printer_putchar('}');
            printer_putchar('\n');
            return 2;
        case '\0':
        default:
            print_pointer(va_arg(*arg_list, void*), true);
            --next;
            return 1;
        }
        break;
    default:
        printer_putchar('%');
        printer_putchar(*next);
        return 1;
    }
}

/** Prints given formatted string to console.
 *
 * @param format printf-style formatting string.
 */
void printk(const char* format, ...) {
    if (str_is_empty(format)) {
        return;
    }

    va_list arg_list;
    va_start(arg_list, format);
    char* next = (char*)format;
    while (*next != '\0') {
        if (*next == '%') {
            ++next;
            int consumed = handle_formatted_argument(next, &arg_list);
            next += consumed - 1;
        } else {
            printer_putchar(*next);
        }
        ++next;
    }
    va_end(arg_list);
}

/** Prints given string to console, terminating it with newline.
 *
 * @param s String to print.
 */
void puts(const char* s) {
    while (*s != '\0') {
        printer_putchar(*s);
        s++;
    }
    printer_putchar('\n');
}
