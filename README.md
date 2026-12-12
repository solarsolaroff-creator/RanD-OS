# RanD OS

Своя операционная система с нуля (без Linux): своё ядро, загрузка, драйверы и
графический рабочий стол.

Текущая версия: **3.14** — две сборки: **x86 (32-bit)** и **x86-64 (long mode)**.

Что нового в 3.14: окна можно перетаскивать за заголовок и разворачивать на весь экран (кнопка [_]), обновлённый интерфейс окон (аккуратнее, чище), горячие клавиши в стиле Windows/Linux (Alt+F4, Ctrl+W, Alt+Tab, Ctrl+Alt+T, Ctrl+C/V, Ctrl+L, F1-F4), браузер-каталог с «скачиванием» приложений формата `.rapp` (hello/notes/calc/weather/music/clock/badapple/raydemo). Встроено демо Bad Apple и raycast-демо (doom-like).

Что нового в 3.13: загрузочный образ диска (`randos.img` / `randos64.img`) —
свой MBR-загрузчик читает ядро прямо с диска, без GRUB и без ISO. Такие образы
пишутся на флешку через Rufus/balenaEtcher/dd и работают как обычный системный
диск (VirtualBox: тип Other/Unknown, контроллер IDE).

Что нового в 3.11: исправлен запуск x86-64 (ошибка в таблицах страниц PAE —
из-за неё ядро падало с тройным сбоем), GRUB-меню с таймаутом 3 секунды и
запасным 32-битным пунктом, обновлённые иконки и палитра, короткие подписи.

## Что внутри

- Multiboot-загрузка через GRUB (ISO), свой экран загрузки и установщик
- GDT / IDT / PIC / PIT (таймер), обработка IRQ
- Клавиатура и мышь PS/2
- VGA 320x200x256 (mode 13h): рабочий стол, окна, иконки, Start-меню
- Блокировка экрана, создание пользователя, темы, стили UI (Windows / Material You / macOS), обои
- Приложения: About, Settings, Browser, Files, Calc, Lock, Terminal, Network,
  Weather, Music, Clock, Help, Store (.rapp), AI, Notes, Paint, Photos
- Свой формат приложений `.rapp` (RAPP1) + магазин пакетов
- ATA PIO: чтение и запись секторов, сохранение настроек/пользователя на диск
- Сеть: PCI + RTL8139, ARP, IPv4, ICMP, UDP, DNS, минимальный TCP/HTTP
- Простой shell (клавиша `T` в GUI) и in-memory файловая система

## Сборка

### 32-bit (x86)

```sh
make            # randos.bin
make iso        # randos.iso (нужен grub-mkrescue)
```

### 64-bit (x86-64)

```sh
make x86_64     # randos64.bin
make iso64      # randos64.iso
```

### Образ диска (флешка / винчестер)

```sh
make disk32     # build/randos.img   (16 МБ)
make disk64     # build/randos64.img (16 МБ)
```

Образ — настоящий загрузочный диск: сектор 0 содержит свой MBR (грузит stage 2),
stage 2 читает ядро с LBA 2048, включает A20, переходит в защищённый режим и
передаёт управление ядру. GRUB не нужен.

Без кросс-компилятора (clang + python-линкер):

```sh
make clang64    # build/randos64.bin
```

64-битная сборка стартует в 32-битном режиме (как требует Multiboot), строит
таблицы страниц (identity map первых 4 ГиБ по 2 МиБ), включает PAE + long mode
и только потом вызывает ядро. Если процессор не умеет long mode, выводится
сообщение в текстовом режиме с просьбой взять 32-битный ISO.

## Реклама

Анимация-ролик: `docs/promo.gif` (или `randos-promo.gif` в релизе).
Стиль — Material Design 3 (Material You): тональные поверхности, скруглённые
карточки с тенями, чипы-пилюли, Roboto, fade-through переходы.
Собирается из реальных скриншотов QEMU:
`python3 tools/promo_m3.py <папка_со_скринами> out.gif`.
(Первая, простая версия — `tools/promo.py`.)

## Запуск

- **Limbo (Android)**: выберите машину **x86_64** и `randos64.iso`, либо
  машину **x86** и `randos.iso`.
- **QEMU**: `qemu-system-x86_64 -cdrom randos64.iso -m 256`
- **Флешка / винчестер**: запишите `randos.img` или `randos64.img` (Rufus в режиме
  «DD», balenaEtcher или `dd if=randos64.img of=/dev/sdX bs=4M`). В VirtualBox
  подключите образ как жёсткий диск (контроллер IDE, тип Other/Unknown).
- **Limbo**: можно указать `randos64.img` как HDD (Hard Disk).
- **VirtualBox**: тип OS — Other/Unknown (32-bit для randos.iso, 64-bit для randos64.iso),
  загрузка с CD.

## Горячие клавиши (GUI)

`1-6` приложения, `7/8/9` тема, `0`/`H` Help, `N` Network, `M` Music,
`C` Clock, `O` Store, `A` AI, `P` проиграть мелодию, `U` стиль UI,
`W` обои, `L` блокировка, `T` терминал, `ESC` закрыть окно.
