# RanD OS - Raspberry Pi (AArch64) from-scratch build
# Requires: clang, ld.lld, llvm-objcopy (or objcopy)
#
# Build:
#   make
# Run in QEMU:
#   make run

CC = clang
LD = ld.lld
OBJCOPY = llvm-objcopy

CFLAGS = -target aarch64-unknown-elf -ffreestanding -nostdlib -nostartfiles \
         -Wall -Wextra -O2 -mgeneral-regs-only

all: kernel8.img

boot.o: boot.S
	$(CC) $(CFLAGS) -c boot.S -o boot.o

kernel.o: kernel.c
	$(CC) $(CFLAGS) -c kernel.c -o kernel.o

wallpaper.o: wallpaper.rgb565
	$(OBJCOPY) -I binary -O elf64-littleaarch64 -B aarch64 wallpaper.rgb565 wallpaper.o

kernel8.elf: boot.o kernel.o wallpaper.o linker.ld
	$(LD) -m aarch64elf -nostdlib -T linker.ld boot.o kernel.o wallpaper.o -o kernel8.elf

kernel8.img: kernel8.elf
	$(OBJCOPY) -O binary kernel8.elf kernel8.img

run: kernel8.img
	qemu-system-aarch64 -M raspi3b -kernel kernel8.img -serial stdio

clean:
	rm -f *.o *.elf *.img wallpaper.rgb565
