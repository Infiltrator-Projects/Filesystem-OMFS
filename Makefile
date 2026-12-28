# SPDX-License-Identifier: GPL-3.0-or-later
CC ?= cc
BYTE_OBJECT = build/bytes.o
MODULE_FLAGS = -ffreestanding -fno-builtin -fno-stack-protector -fno-tree-loop-distribute-patterns -mno-red-zone -mgeneral-regs-only -fcf-protection=none -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -nostdlib -Wl,-Bsymbolic,-z,defs,-z,noexecstack,-z,relro,-z,now,-z,nopack-relative-relocs,-z,max-page-size=4096
ifneq ($(findstring -fsanitize=,$(CFLAGS)),)
BYTE_OBJECT =
MODULE_FLAGS = -Wl,-z,defs
endif
CFLAGS ?= -O2 -march=x86-64 -mtune=generic
COMMON_INCLUDE ?= Libraries/include
BASE = -std=c11 -Wall -Wextra -Werror -I$(COMMON_INCLUDE)
SRC = native/filesystems/omfs/omfs.c
.PHONY: all check clean
all: build/OMFS.so
build/OMFS.so: $(SRC) native/filesystems/omfs/offline.h $(COMMON_INCLUDE)/infiltratr/filesystem_block_map_v2.h Makefile $(BYTE_OBJECT)
	mkdir -p build
	$(CC) $(BASE) $(CFLAGS) -fPIC -fvisibility=hidden -shared $(MODULE_FLAGS) -o $@ $< $(BYTE_OBJECT)
ifeq ($(findstring -fsanitize=,$(CFLAGS)),)
	bash tests/check-single-driver.sh $@
endif
build/test_omfs: tests/test_omfs.c Libraries/tests/filesystem_allocation_pages.h Makefile
	mkdir -p build
	$(CC) $(BASE) $(CFLAGS) -o $@ $< -ldl
build/test_updates: tests/test_updates.c Makefile
	mkdir -p build
	$(CC) $(BASE) $(CFLAGS) -o $@ $< -ldl
build/test_lifecycle: tests/test_lifecycle.c Makefile
	mkdir -p build
	$(CC) $(BASE) $(CFLAGS) -o $@ $< -ldl
check: all build/test_omfs build/test_updates build/test_lifecycle
	build/test_lifecycle ./build/OMFS.so omfs 512
	build/test_lifecycle ./build/OMFS.so omfs 4096
	build/test_omfs ./build/OMFS.so
	build/test_updates ./build/OMFS.so
clean:
	rm -rf build

# The compiler may emit block copies after whole-program optimisation.
build/bytes.o: native/bytes.c Makefile
	mkdir -p build
	$(CC) $(BASE) $(CFLAGS) -fno-lto -fPIC -fvisibility=hidden -ffreestanding -fno-builtin -fno-stack-protector -fno-tree-loop-distribute-patterns -mno-red-zone -mgeneral-regs-only -fcf-protection=none -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -c $< -o $@
