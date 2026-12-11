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

## Вариант A2: Limbo PC Emulator — 64-битная сборка (x86-64)
`randos64.iso` / `randos64.bin` — то же ядро, но в long mode (реальная x86-64).

1. В Limbo создайте машину:
   - Architecture: **x86_64**
   - Machine type: pc/q35
   - CPU: qemu64 / default (нужна поддержка long mode)
   - RAM: 128-256 MB
   - Boot: CDROM = `randos64.iso`
   - Graphics: VGA
2. Запустите.
3. Если машина x86 (32-bit) — берите `randos.iso`, 64-битное ядро в ней не
   загрузится (вместо чёрного экрана оно покажет текстовое сообщение).

## Вариант B: Termux + QEMU (Android)
```sh
pkg install qemu-system-i386 qemu-system-x86-64
qemu-system-i386 -kernel randos.bin -m 128M
# или 64-битная:
qemu-system-x86_64 -cdrom randos64.iso -m 256M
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
