# SPDX-License-Identifier: Apache-2.0
# Copyright 2023 Charles University

### Compiler, assembler and linker options
#
# All the options are described in detail in the GCC
# and binutils documentation. A brief description of
# some of the specific ones:
#
# -O2                         ... basic optimizations
# -ffreestanding              ... a compilation without standard library and main()
# -nostdlib                   ... do not look for standard library in system directories
# -nostdinc                   ... do not look for standard header files in system directories
# -fno-pic                    ... do not generate position independent code using $gp
# -fno-builtin                ... do not recognize built-in functions without __builtin_ prefix
#ifdef IS_MIPS
# -march=r4000                ... generate code for MIPS R4000
# -mabi=32                    ... use standard 32 bit ABI
# -mgp32                      ... general purpose registers are 32 bit
# -msoft-float                ... do not generate floating point instructions
# -mlong32                    ... ints, long and pointers are 32 bit
# -G 0                        ... threshold for putting objects into small data/bss sections
# -mno-abicalls               ... do not generate SVR4-style position independent code
#endif
#ifdef IS_RISCV
# -mstrict-align              ... force strict alignment, because MSIM requires it
# -mno-riscv-attribute        ... do not emit RISC-V attibute to record extra information into ELF objects
# -msmall-data-limit=0        ... do not put small static data into a special section
# -march=rv32g                ... enable only basic extensions
#endif
#


-include ../config.mk

#ifdef IS_MIPS
CCFLAGS = -ffile-prefix-map=$(SRC_BASE)= -I$(SRC_BASE)libc/include -O2 -march=r4000 -mabi=32 -mgp32 -msoft-float -mlong32 -G 0 -mno-abicalls -fno-pic -fno-builtin -ffreestanding -nostdlib -nostdinc -pipe -Wall -Wextra -Werror -Wno-unused-parameter -Wmissing-prototypes -g3 -std=c11
ASFLAGS = -I$(SRC_BASE)libc/include -march=r4000 -mabi=32 -mgp32 -msoft-float -mlong32 -G 0 -mno-abicalls -fno-pic -fno-builtin -ffreestanding -nostdlib -nostdinc -pipe -Wall -Wextra -Werror -Wno-unused-parameter -Wmissing-prototypes -g3 -std=c11 -I. -D__ASM__
#endif
#ifdef IS_RISCV
CCFLAGS = -ffile-prefix-map=$(SRC_BASE)= -I$(SRC_BASE)libc/include -O2 -msmall-data-limit=0 -mstrict-align -fno-pic -fno-builtin -ffreestanding -nostdlib -nostdinc -mno-riscv-attribute -pipe -Wall -Wextra -Werror -Wno-unused-parameter -Wmissing-prototypes -g3 -std=c11 -march=rv32g
ASFLAGS = -I$(SRC_BASE)libc/include -msmall-data-limit=0 -mstrict-align -fno-pic -fno-builtin -ffreestanding -nostdlib -nostdinc -mno-riscv-attribute -pipe -Wall -Wextra -Werror -Wno-unused-parameter -Wmissing-prototypes -g3 -std=c11 -I. -D__ASM__ -march=rv32g
#endif
LDFLAGS = -G 0 -static -g -Llibc
LDFLAGS_LIBS = -lc

### Userspace linker script

LINKER_SCRIPT = $(SRC_BASE)app.lds

### Auto-discover applications in apps/ directory
# Each subdirectory in apps/ becomes a separate binary

APP_DIRS := $(wildcard apps/*)
APP_NAMES := $(notdir $(APP_DIRS))

# When building a userspace test, init.bin comes from test sources, not apps/init
ifneq ($(USERSPACE_TEST_SOURCES),)
APP_NAMES := $(filter-out init,$(APP_NAMES))
endif

# For each app, find all .c and .S source files
define APP_SOURCES_template
$(1)_SOURCES := $$(wildcard apps/$(1)/*.c) $$(wildcard apps/$(1)/*.S)
$(1)_OBJECTS := $$(addsuffix .o,$$(basename $$($(1)_SOURCES)))
$(1)_DEPS := $$(addsuffix .dep,$$(basename $$($(1)_SOURCES)))
endef

$(foreach app,$(APP_NAMES),$(eval $(call APP_SOURCES_template,$(app))))

# Generate list of all binaries and other artifacts
ALL_BINARIES := $(addsuffix .bin,$(APP_NAMES))
ALL_RAW := $(addsuffix .raw,$(APP_NAMES))
ALL_MAPS := $(addsuffix .map,$(APP_NAMES))
ALL_DISASM := $(addsuffix .disasm,$(APP_NAMES))

# Collect all objects and deps for cleanup
ALL_OBJECTS := $(foreach app,$(APP_NAMES),$($(app)_OBJECTS))
ALL_DEPS := $(foreach app,$(APP_NAMES),$($(app)_DEPS))

### Userspace test mode: build sources as init.bin

ifneq ($(USERSPACE_TEST_SOURCES),)
TEST_OBJECTS := $(addsuffix .o,$(basename $(USERSPACE_TEST_SOURCES)))
TEST_DEPS    := $(addsuffix .dep,$(basename $(USERSPACE_TEST_SOURCES)))
ALL_OBJECTS  += $(TEST_OBJECTS)
ALL_DEPS     += $(TEST_DEPS)
ALL_BINARIES += init.bin
ALL_RAW      += init.raw
ALL_MAPS     += init.map
ALL_DISASM   += init.disasm

EXTRA_APPS   := $(notdir $(basename $(filter-out %/test.c,$(wildcard $(SRC_BASE)$(dir $(USERSPACE_TEST_SOURCES))*.c))))
ALL_BINARIES += $(addsuffix .bin,$(EXTRA_APPS))
ALL_RAW      += $(addsuffix .raw,$(EXTRA_APPS))
ALL_MAPS     += $(addsuffix .map,$(EXTRA_APPS))
ALL_DISASM   += $(addsuffix .disasm,$(EXTRA_APPS))
ALL_DEPS     += $(addsuffix .dep,$(addprefix $(dir $(USERSPACE_TEST_SOURCES)),$(EXTRA_APPS)))
endif

LIB_DEPS = libc/libc.a

.PHONY: .FORCE all clean distclean dir-tree list-apps disk

all: $(ALL_BINARIES) $(ALL_DISASM)
ifneq ($(ALL_BINARIES)$(USERSPACE_TEST_SOURCES),)
all: disk.img
endif

list-apps:
	@echo "Discovered applications:"
	@$(foreach app,$(APP_NAMES),echo "  - $(app) ($(words $($(app)_SOURCES)) source files)";)
	@echo ""
	@echo "Will build: $(ALL_BINARIES)"

dir-tree:
	@for i in $(ALL_OBJECTS); do mkdir -p `dirname $$i`; done

distclean: clean
	$(MAKE) -C libc distclean
	rm -f $(ALL_BINARIES) $(ALL_RAW) $(ALL_MAPS) $(ALL_DISASM) disk.img

clean:
	$(MAKE) -C libc clean
	rm -f $(ALL_BINARIES) $(ALL_RAW) $(ALL_MAPS) $(ALL_DISASM) disk.img
	find apps -\( -name '*.o' -o -name '*.dep' -\) -exec rm -f \{\} \;
	find tests -\( -name '*.o' -o -name '*.dep' -\) -exec rm -f \{\} \; 2>/dev/null; true

-include $(ALL_DEPS)

### Building each app

%.disasm: %.raw
	$(OBJDUMP) -d -S $< > $@

%.bin: %.raw
	$(OBJCOPY) -O binary $< $@

# Template for linking each app
define LINK_APP_template
$(1).raw: $(LINKER_SCRIPT) $$($(1)_OBJECTS) $(LIB_DEPS)
	$(LD) $(LDFLAGS) -T $(LINKER_SCRIPT) -Map $(1).map -o $$@ $$($(1)_OBJECTS) $(LDFLAGS_LIBS)
endef

$(foreach app,$(APP_NAMES),$(eval $(call LINK_APP_template,$(app))))

### Userspace test binary

ifneq ($(USERSPACE_TEST_SOURCES),)
init.raw: $(LINKER_SCRIPT) $(TEST_OBJECTS) $(LIB_DEPS)
	$(LD) $(LDFLAGS) -T $(LINKER_SCRIPT) -Map init.map -o $@ $(TEST_OBJECTS) $(LDFLAGS_LIBS)

define EXTRA_APP_LINK_template
$(1).raw: $(LINKER_SCRIPT) $(dir $(USERSPACE_TEST_SOURCES))$(1).o $(LIB_DEPS)
	$(LD) $(LDFLAGS) -T $(LINKER_SCRIPT) -Map $(1).map -o $$@ $(dir $(USERSPACE_TEST_SOURCES))$(1).o $(LDFLAGS_LIBS)
endef
$(foreach app,$(EXTRA_APPS),$(eval $(call EXTRA_APP_LINK_template,$(app))))
endif

### Disk image

ifneq ($(ALL_BINARIES)$(USERSPACE_TEST_SOURCES),)
disk.img: $(ALL_BINARIES)
disk.img:
	mkdir -p _disk_root
	cp $^ _disk_root/
	python3 $(SRC_BASE)../tools/mkminixfs.py _disk_root $@
	rm -rf _disk_root

disk: disk.img
else
disk:
endif

### Libraries

libc/libc.a: .FORCE
	$(MAKE) -C libc all

### Default patterns for compilation

%.o: %.c | dir-tree
	$(CC) $(CCFLAGS) $(SHARED_EXTRA_CFLAGS) -MD -MF $*.dep -c -o $@ $<

%.o: %.S | dir-tree
	$(CC) $(ASFLAGS) -c -o $@ $<
