# RanD OS — Raspberry Pi edition (from scratch)

Отдельная from-scratch версия RanD OS под Raspberry Pi (ARM64/AArch64).

Это **не Linux** и не порт Linux-ядра. Это наш маленький bare-metal kernel.

## Что есть
- AArch64 boot (`boot.S`)
- UART0 shell (`rand@rpi$`)
- Framebuffer GUI (800x480, mailbox) — рабочий стол, окно, панель, курсор
- Обои (встроены в образ)
- Приложения: **About, Apps, Notes, Sys, Clock**
- Shell-команды: `help about uname whoami echo ls clear neofetch gui install run apps store reboot`
- Каталог `.rapp` пакетов (hello/notes/calc/weather/music/clock/sysinfo/firefox/chromium/git/python/badapple) — пока заглушки/порты
- Цель: Raspberry Pi 3 (BCM2837), также можно запускать в QEMU `raspi3b`

## Управление (UART/serial)
- `W/A/S/D` (или `I/J/K/L`) — движение курсора
- `Enter`/`Space` — клик
- `Q` — закрыть окно
- `1..5` — открыть приложение
- `T` — текстовая shell (назад: `gui`)
- `H` — подсказка

## Сборка
```sh
make
```
Нужны: `clang`, `ld.lld`, `llvm-objcopy` (или `objcopy`).

## Запуск в QEMU
```sh
make run
# или
qemu-system-aarch64 -M raspi3b -kernel kernel8.img -serial stdio
```

## Запуск на реальном Raspberry Pi 3
1. Отформатируй SD карту (FAT32 boot partition).
2. Скопируй на SD: `kernel8.img` и `config.txt` (из этой папки).
3. Также нужны стандартные boot файлы Raspberry Pi firmware (`bootcode.bin`, `start.elf`, `fixup.dat`) на boot-разделе.
4. Подключи UART (GPIO14/15) для управления или HDMI для экрана.
5. Включи питание.

## Примечание
Это базовая RPi-версия «с нуля» специально под Raspberry Pi. Сейчас GUI управляется через UART (USB-клавиатура/мышь HID пока не реализованы). Дальше можно наращивать драйверы и реальные порты приложений.
