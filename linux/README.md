# RanD OS (Real / Linux-based) v1.0

Это **реальная** версия RanD OS на базе Linux (Alpine minirootfs как база сборки).

Почему на базе Linux: драйверы, файловая система, процессы/память, диски и сетевой стек
в реальной рабочей ОС предоставляет ядро Linux. RanD OS добавляет поверх этого
собственную систему: брендинг, desktop-меню, настройки, свой пакетный менеджер и репозиторий пакетов.

## Что есть

- **Свой пакетный менеджер**: `randpkg` (формат `.randpkg.tar.gz`, свой индекс, install/remove/search/list).
- **Свой репозиторий пакетов**: `packages/repo/` + индекс `index.tsv`.
- **Рабочий стол/меню**: `randos-desktop` (браузер, файлы, настройки, магазин приложений, система, shell).
- **Реальный браузер (лаунчер)**: `randos-browser` запускает реальный браузер (Firefox/Chromium/Netsurf/Links/Lynx/w3m).
- **Файлы/диски/процессы/память/сеть**: реальные инструменты Linux (`ls`, `df`, `free`, `ps`, `ip` и т.д.).
- **Версии под эмуляторы**: конфиги для QEMU x86_64, aarch64, i386 (`configs/`).
- **Сборка rootfs**: `build/build.sh` собирает rootfs под цель.

## Быстрый локальный запуск (demo, работает прямо сейчас)

```sh
cd /data/user/0/cat.narezany.margycode/files/workspace/rand-os/linux
./build/build.sh run-local
```

## Пакетный менеджер randpkg

```sh
export RANDOS_ROOT=/tmp/randos
export RANDPKG_REPO=./packages/repo
./randpkg/randpkg update
./randpkg/randpkg list
./randpkg/randpkg install hello-randos
./randpkg/randpkg installed
./randpkg/randpkg remove hello-randos
```

## Сборка rootfs для эмулятора

```sh
# QEMU x86_64
./build/build.sh rootfs qemu-x86_64
./build/build.sh qemu qemu-x86_64

# QEMU aarch64
./build/build.sh rootfs qemu-aarch64
./build/build.sh qemu qemu-aarch64

# QEMU i386
./build/build.sh rootfs qemu-i386
./build/build.sh qemu qemu-i386
```

Сборка rootfs скачивает Alpine minirootfs для выбранной архитектуры и накладывает RanD OS overlay.
Для полного загрузочного запуска в QEMU нужны ядро (`vmlinuz-lts`) и initramfs для целевой архитектуры
(положить в `dist/<target>/boot/`).

## Структура

- `randpkg/randpkg` — собственный пакетный менеджер
- `packages/repo/` — репозиторий пакетов (.randpkg.tar.gz + index.tsv)
- `rootfs/` — overlay RanD OS (брендинг, конфиги, /usr/bin)
- `configs/` — цели эмуляторов
- `build/build.sh` — сборка/запуск
- `dist/` — артефакты сборки (создаётся)

## Формат пакета randpkg

Архив `name-version.randpkg.tar.gz` содержит:
- `PKGINFO` (name, version, description)
- `files/` — дерево файлов, которое распаковывается в корень системы
