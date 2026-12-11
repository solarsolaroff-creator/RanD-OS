# RanD OS build
# Option 1 (cross gcc): make
# Option 2 (clang+lld):  make CC=clang LD=ld.lld AS="clang -target i686-unknown-elf -c"

CC ?= i686-elf-gcc
AS ?= i686-elf-as
LD ?= $(CC)

CFLAGS = -std=gnu99 -ffreestanding -O2 -Wall -Wextra -target i686-unknown-elf
GCC_CFLAGS = -std=gnu99 -ffreestanding -O2 -Wall -Wextra
LDFLAGS_GCC = -T linker.ld -ffreestanding -O2 -nostdlib -lgcc
LDFLAGS_LLD = -m elf_i386 -T linker.ld -nostdlib

OBJS = build/boot.o build/kernel.o
KERNEL = build/randos.bin
ISO = build/randos.iso

all: $(KERNEL)

build:
	mkdir -p build

build/boot.o: boot.s | build
	$(AS) boot.s -o build/boot.o

build/kernel.o: kernel.c | build
	$(CC) -c kernel.c -o build/kernel.o $(GCC_CFLAGS)

$(KERNEL): $(OBJS) linker.ld
	$(LD) -o $(KERNEL) $(OBJS) $(LDFLAGS_GCC)

# Clang build (needs lld): make clang
clang: | build
	clang -target i686-unknown-elf -c boot.s -o build/boot.o
	clang -target i686-unknown-elf -ffreestanding -O2 -Wall -Wextra -c kernel.c -o build/kernel.o
	ld.lld -m elf_i386 -T linker.ld -nostdlib -o build/randos.bin build/boot.o build/kernel.o

run: $(KERNEL)
	qemu-system-i386 -kernel $(KERNEL) -m 128M

iso: $(KERNEL)
	mkdir -p build/isodir/boot/grub
	cp $(KERNEL) build/isodir/boot/randos.bin
	cp grub.cfg build/isodir/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO) build/isodir

clean:
	rm -rf build

.PHONY: all clang run iso clean
