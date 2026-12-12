# RanD OS

Своя операционная система с нуля (без Linux): своё ядро, загрузка, драйверы и
графический рабочий стол.

Текущая версия: **3.11** — две сборки: **x86 (32-bit)** и **x86-64 (long mode)**.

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

Без кросс-компилятора (clang + python-линкер):

```sh
make clang64    # build/randos64.bin
```

64-битная сборка стартует в 32-битном режиме (как требует Multiboot), строит
таблицы страниц (identity map первых 4 ГиБ по 2 МиБ), включает PAE + long mode
и только потом вызывает ядро. Если процессор не умеет long mode, выводится
сообщение в текстовом режиме с просьбой взять 32-битный ISO.

## Запуск

- **Limbo (Android)**: выберите машину **x86_64** и `randos64.iso`, либо
  машину **x86** и `randos.iso`.
- **QEMU**: `qemu-system-x86_64 -cdrom randos64.iso -m 256`
- **VirtualBox**: тип OS — Other/Unknown (32-bit для randos.iso, 64-bit для randos64.iso),
  загрузка с CD.

## Горячие клавиши (GUI)

`1-6` приложения, `7/8/9` тема, `0`/`H` Help, `N` Network, `M` Music,
`C` Clock, `O` Store, `A` AI, `P` проиграть мелодию, `U` стиль UI,
`W` обои, `L` блокировка, `T` терминал, `ESC` закрыть окно.
