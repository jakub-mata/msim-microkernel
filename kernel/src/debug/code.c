// SPDX-License-Identifier: Apache-2.0
// Copyright 2019 Charles University

#include <debug/code.h>
#include <lib/print.h>

static inline void print_address(uintptr_t addr) {
    printk("%0x", addr);
}

static inline void print_delimeter() {
    printk("%s", ":        ");
}

static inline void print_instr_opcode(unsigned* address) {
    printk("%0x", *address);
}

static void dump_instruction(uintptr_t address) {
    print_address(address);
    print_delimeter();
    print_instr_opcode((unsigned*)address);
}

/** Dump function code at given address.
 *
 * Generally, the output should look like disassembly without
 * mnemonics part.
 *
 * @param name Function name to print in header.
 * @param address Function address.
 * @param instruction_count How many instructions to print.
 */
void debug_dump_function(const char* name, uintptr_t address, size_t instruction_count) {
    printk("%x <%s>:\n", address, name);
    for (size_t i = 0; i < instruction_count; ++i) {
        if (i != 0)
            printk("%c", '\n');
        dump_instruction(address);
        address += sizeof(uintptr_t);
    }
}
