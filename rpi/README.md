# RanD OS — Raspberry Pi edition (from scratch)

Отдельная from-scratch версия RanD OS под Raspberry Pi (ARM64/AArch64).

Это **не Linux** и не порт Linux-ядра. Это наш маленький bare-metal kernel.

## Что есть
- AArch64 boot (`boot.S`)
- UART0 shell (`rand@rpi$`)
- Команды: `help about uname whoami echo clear ticks fb reboot`
- Framebuffer (640x480, через mailbox) — простой баннер
- Цель: Raspberry Pi 3 (BCM2837), также можно запускать в QEMU `raspi3b`

## Сборка
```sh
make
```
Нужны: `clang`, `ld.lld`, `llvm-objcopy`.

## Запуск в QEMU
```sh
make run
# или
qemu-system-aarch64 -M raspi3b -kernel kernel8.img -serial stdio -nographic
```

## Запуск на реальном Raspberry Pi 3
1. Отформатируй SD карту (FAT32 boot partition).
2. Скопируй на SD: `kernel8.img` и `config.txt` (из этой папки).
3. Также нужны стандартные boot файлы Raspberry Pi firmware (`bootcode.bin`, `start.elf`, `fixup.dat`) на boot-разделе.
4. Подключи UART (GPIO14/15) или HDMI.
5. Включи питание.

## Примечание
Это базовая версия «с нуля» специально под Raspberry Pi. GUI/драйверы/пакеты
можно наращивать дальше (USB, SD, сеть, свой GUI).
