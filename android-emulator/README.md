# RanD OS на Android-эмуляторе

## Вариант A: Limbo PC Emulator (Android) — для версии с нуля (x86)
RanD OS (from scratch) — это 32-bit x86 Multiboot ядро (`randos.bin`).

1. Соберите ядро на ПК/Linux:
   ```sh
   make        # нужен i686-elf-gcc
   make iso    # нужен grub-mkrescue, xorriso, mtools
   ```
2. Скопируйте `randos.iso` (или `randos.bin`) на телефон.
3. В Limbo создайте машину:
   - Architecture: x86
   - Machine type: pc/q35
   - CPU: default / qemu32
   - RAM: 128 MB (достаточно)
   - Boot: CDROM = `randos.iso` (или Kernel = `randos.bin` для прямой загрузки)
   - Graphics: VGA
4. Запустите.

## Вариант B: Termux + QEMU (Android)
```sh
pkg install qemu-system-i386
qemu-system-i386 -kernel randos.bin -m 128M
# или
qemu-system-i386 -cdrom randos.iso -m 128M
```

## Вариант C: Локально в этом окружении (без эмулятора ПК)
Linux-based demo (не from-scratch):
```sh
cd /data/user/0/cat.narezany.margycode/files/workspace/rand-os/linux
./build/build.sh run-local
```

## Примечание
Собрать `randos.bin` прямо на aarch64-Android без кросс-компилятора i686-elf сложно.
Если нужно, можно добавить CI/скрипт сборки через Docker или готовый toolchain.
