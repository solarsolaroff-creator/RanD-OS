# RanD OS — Raspberry Pi edition (from scratch)

Отдельная from-scratch версия RanD OS под Raspberry Pi (ARM64/AArch64).

Это **не Linux** и не порт Linux-ядра. Это наша собственная bare-metal ОС.

## Что есть
- AArch64 boot (`boot.S`)
- UART0 shell (`rand@rpi$`)
- Framebuffer GUI (800x480, mailbox) — рабочий стол, окно, панель, курсор
- Обои (встроены в образ)
- Экран установки (welcome → user → install → desktop)
- Приложения: **About, Apps, Notes, Sys, Clock**
- Shell-команды: `help about uname whoami echo ls clear neofetch gui install run apps store reboot`
- Каталог `.rapp` пакетов (hello/notes/calc/weather/music/clock/sysinfo/firefox/chromium/git/python/badapple) — пока заглушки/порты
- Цель: Raspberry Pi 3 (BCM2837), также можно запускать в QEMU `raspi3b`

## Файлы
- `kernel8.img` — ядро (маленький файл, удобно для QEMU)
- `randos-rpi.img` — полный образ SD-карты (готовый к записи)
- `config.txt` — конфиг загрузки Raspberry Pi
- `wallpaper.rgb565` — обои (исходник для сборки)

## Управление
### На реальном Raspberry Pi / через UART
- `W/A/S/D` (или `I/J/K/L`) — движение курсора
- `Enter`/`Space` — клик
- `Q` — закрыть окно
- `1..5` — открыть приложение
- `T` — текстовая shell (назад: `gui`)
- `H` — подсказка

### В QEMU + VNC
- VNC показывает экран.
- Клавиатура вводится через serial (Termux/консоль), поэтому запускай с `-serial stdio`.

## Запуск на реальном Raspberry Pi 3 (рекомендуется)
1. Возьми SD-карту.
2. Запиши на неё `randos-rpi.img` (Rufus в режиме DD / Win32 Disk Imager / balenaEtcher).
3. Вставь SD в Raspberry Pi 3 и включи питание.
4. Для управления используй UART (GPIO14/15), для экрана — HDMI.

> Для Raspberry Pi **не нужен ISO**. Нужен именно образ SD (`.img`).

## Запуск в QEMU (ПК)
```sh
qemu-system-aarch64 -M raspi3b -m 1G -kernel kernel8.img -serial stdio
```

## Запуск в Termux (Android) + VNC
1. Установи QEMU и VNC-клиент (AVNC/MultiVNC).
2. Запусти:
```bash
qemu-system-aarch64 -M raspi3b -m 1G -kernel /sdcard/Documents/RanDOS/kernel8_rpi.img -vnc :1 -serial stdio
```
3. В VNC подключись к `127.0.0.1:5901`.
4. Клавиши нажимай в Termux (Enter/имя пользователя латиницей).

## Сборка
```sh
make
```
Нужны: `clang`, `ld.lld`, `llvm-objcopy` (или `objcopy`).

## Примечание
Это базовая RPi-версия «с нуля» специально под Raspberry Pi 3. USB HID (клавиатура/мышь напрямую) пока не реализован, поэтому управление идёт через UART/serial. Сборка под другие ARM-компьютеры/UEFI — отдельная задача.
