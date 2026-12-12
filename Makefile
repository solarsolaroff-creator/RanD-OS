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

# ---------------- x86-64 ----------------
KERNEL64 = build/randos64.bin
ISO64 = build/randos64.iso
CFLAGS64 = -std=gnu99 -ffreestanding -O2 -Wall -Wextra -fno-pie -mno-red-zone \
           -mno-sse -mno-mmx -mno-80387 -fno-asynchronous-unwind-tables -fno-stack-protector

x86_64: $(KERNEL64)

$(KERNEL64): boot64.s kernel.c linker64.ld | build
	gcc -m64 -c boot64.s -o build/boot64.o
	gcc -m64 $(CFLAGS64) -c kernel.c -o build/kernel64.o
	ld -m elf_x86_64 -T linker64.ld -nostdlib -o $(KERNEL64) build/boot64.o build/kernel64.o

# x86-64 build with clang (no ld.lld needed: uses build/link64.py)
clang64:
	mkdir -p build64
	clang -target x86_64-unknown-elf -c boot64.s -o build64/boot64.o
	clang -target x86_64-unknown-elf $(CFLAGS64) -c kernel.c -o build64/kernel64.o
	python3 build/link64.py $(KERNEL64) build64/boot64.o build64/kernel64.o

iso64: $(KERNEL64)
	mkdir -p build/isodir64/boot/grub
	cp $(KERNEL64) build/isodir64/boot/randos64.bin
	cp $(KERNEL) build/isodir64/boot/randos.bin
	cp grub64.cfg build/isodir64/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO64) build/isodir64

# ---------------- raw disk images ----------------
disk32: $(KERNEL)
	clang -target i686-unknown-elf -c boot/mbr.s -o build/mbr.o
	clang -target i686-unknown-elf -c boot/stage2.s -o build/stage2.o
	python3 build/flat16.py build/mbr.o build/mbr.bin
	python3 build/flat16.py build/stage2.o build/stage2.bin
	python3 build/mkdisk.py $(KERNEL) build/randos.img 16

disk64: $(KERNEL64)
	clang -target i686-unknown-elf -c boot/mbr.s -o build/mbr.o
	clang -target i686-unknown-elf -c boot/stage2.s -o build/stage2.o
	python3 build/flat16.py build/mbr.o build/mbr.bin
	python3 build/flat16.py build/stage2.o build/stage2.bin
	python3 build/mkdisk.py $(KERNEL64) build/randos64.img 16

clean:
	rm -rf build build64 isodir

.PHONY: all clang run iso clean x86_64 clang64 iso64 disk32 disk64
