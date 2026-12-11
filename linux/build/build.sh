#!/bin/sh
# RanD OS Linux builder
# Usage:
#   ./build/build.sh rootfs <config>    - собрать rootfs для цели
#   ./build/build.sh run-local          - запустить RanD OS локально (proot/chroot-like demo)
#   ./build/build.sh qemu <config>      - показать/подготовить запуск QEMU
#
# Примеры:
#   ./build/build.sh rootfs qemu-x86_64
#   ./build/build.sh qemu qemu-aarch64

set -eu

BASE_DIR="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
DIST_DIR="$BASE_DIR/dist"
ROOTFS_OVERLAY="$BASE_DIR/rootfs"
PACKAGES_DIR="$BASE_DIR/packages/repo"
RANDPKG="$BASE_DIR/randpkg/randpkg"

log() { printf '[randos-build] %s\n' "$*"; }
err() { printf '[randos-build] ERROR: %s\n' "$*" >&2; }

need_cmd() {
    command -v "$1" >/dev/null 2>&1 || { err "нужна команда: $1"; return 1; }
}

load_config() {
    cfg="$1"
    cfg_file="$BASE_DIR/configs/${cfg}.conf"
    [ -f "$cfg_file" ] || { err "нет конфига: $cfg_file"; exit 1; }
    # shellcheck disable=SC1090
    . "$cfg_file"
}

build_rootfs() {
    target="$1"
    load_config "$target"

    need_cmd wget || need_cmd curl || { err "нужен wget или curl"; exit 1; }
    need_cmd tar

    work="$DIST_DIR/$TARGET_NAME"
    root="$work/rootfs"
    mkdir -p "$work"

    miniroot="alpine-minirootfs-${ALPINE_VERSION}.0-${ALPINE_ARCH}.tar.gz"
    url="$ALPINE_MIRROR/v${ALPINE_VERSION}/releases/${ALPINE_ARCH}/$miniroot"

    if [ ! -f "$work/$miniroot" ]; then
        log "Скачиваю Alpine minirootfs: $url"
        if command -v wget >/dev/null 2>&1; then
            wget -O "$work/$miniroot" "$url"
        else
            curl -L -o "$work/$miniroot" "$url"
        fi
    else
        log "Использую кеш: $work/$miniroot"
    fi

    log "Распаковываю rootfs..."
    rm -rf "$root"
    mkdir -p "$root"
    tar -xzf "$work/$miniroot" -C "$root"

    log "Применяю overlay RanD OS..."
    (cd "$ROOTFS_OVERLAY" && tar -cf - .) | (cd "$root" && tar -xf -)

    # install randpkg itself
    mkdir -p "$root/usr/local/bin" "$root/usr/share/randos/repo" "$root/var/lib/randpkg"
    cp "$RANDPKG" "$root/usr/local/bin/randpkg"
    chmod +x "$root/usr/local/bin/randpkg"
    cp -r "$PACKAGES_DIR"/. "$root/usr/share/randos/repo/"

    # basic config
    echo "randos-$TARGET_NAME" > "$root/etc/hostname"
    mkdir -p "$root/etc/network"
    cat > "$root/etc/network/interfaces" <<'NET'
auto lo
iface lo inet loopback

auto eth0
iface eth0 inet dhcp
NET

    # profile
    cat > "$root/etc/profile.d/randos.sh" <<'PROF'
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
[ -f /etc/motd ] && cat /etc/motd
PROF

    # init script for simple boot (OpenRC will be used if installed)
    cat > "$root/etc/randos/target.conf" <<EOF
TARGET_NAME=$TARGET_NAME
ARCH=$ARCH
ALPINE_ARCH=$ALPINE_ARCH
EOF

    log "Rootfs готов: $root"
    log "Размер: $(du -sh "$root" 2>/dev/null | cut -f1)"
    log "Дальше: установите ядро/bootloader для цели или используйте run-qemu.sh"
}

make_run_script() {
    target="$1"
    load_config "$target"
    work="$DIST_DIR/$TARGET_NAME"
    root="$work/rootfs"
    [ -d "$root" ] || { err "сначала соберите rootfs: ./build/build.sh rootfs $target"; exit 1; }

    mkdir -p "$work/boot"

    cat > "$work/run-qemu.sh" <<EOF
#!/bin/sh
# Запуск RanD OS ($TARGET_NAME) в QEMU
# Требования: $QEMU_BIN, ядро Linux и initramfs для $ALPINE_ARCH
set -eu
DIR="\$(CDPATH= cd -- "\$(dirname -- "\$0")" && pwd)"
KERNEL="\${KERNEL:-\$DIR/boot/vmlinuz-lts}"
INITRD="\${INITRD:-\$DIR/boot/initramfs-lts}"
DISK="\${DISK:-\$DIR/disk.qcow2}"

if [ ! -f "\$DISK" ]; then
  echo "Создаю диск \$DISK (2G)..."
  qemu-img create -f qcow2 "\$DISK" 2G
  echo "Диск создан. Установите систему в образ или используйте -kernel/-initrd."
fi

exec $QEMU_BIN \\
  -machine $QEMU_MACHINE \\
  -m 512M \\
  -smp 2 \\
  -kernel "\$KERNEL" \\
  -initrd "\$INITRD" \\
  -append "console=$QEMU_CONSOLE root=/dev/vda rw" \\
  -drive file="\$DISK",if=virtio,format=qcow2 \\
  -netdev user,id=net0 \\
  -device virtio-net-pci,netdev=net0 \\
  -nographic
EOF
    chmod +x "$work/run-qemu.sh"
    log "Создан скрипт запуска: $work/run-qemu.sh"
    log "Положите ядро в $work/boot/vmlinuz-lts и initramfs в $work/boot/initramfs-lts"
}

run_local() {
    log "Локальный запуск RanD OS (demo) на текущей системе"
    tmp="$DIST_DIR/local"
    rm -rf "$tmp"
    mkdir -p "$tmp"
    # emulate rootfs overlay in temp
    (cd "$ROOTFS_OVERLAY" && tar -cf - .) | (cd "$tmp" && tar -xf -)
    mkdir -p "$tmp/usr/local/bin" "$tmp/usr/share/randos/repo" "$tmp/var/lib/randpkg"
    cp "$RANDPKG" "$tmp/usr/local/bin/randpkg"
    chmod +x "$tmp/usr/local/bin/randpkg"
    cp -r "$PACKAGES_DIR"/. "$tmp/usr/share/randos/repo/"

    export PATH="$tmp/usr/bin:$tmp/usr/local/bin:$PATH"
    export RANDPKG_REPO="$tmp/usr/share/randos/repo"
    export RANDOS_ROOT="$tmp"
    # adjust randpkg to use local root
    mkdir -p "$tmp/var/lib/randpkg" "$tmp/var/cache/randpkg"
    touch "$tmp/var/lib/randpkg/installed"

    echo
    cat "$tmp/etc/motd"
    echo
    echo "(Локальный demo-режим. Файлы ставятся в $tmp)"
    echo
    # run desktop with RANDOS_ROOT awareness
    RANDOS_ROOT="$tmp" RANDPKG_REPO="$tmp/usr/share/randos/repo" HOME="${HOME:-/root}" \
        sh "$tmp/usr/bin/randos-desktop"
}

usage() {
    echo "Usage:"
    echo "  ./build/build.sh rootfs <qemu-x86_64|qemu-aarch64|qemu-i386>"
    echo "  ./build/build.sh qemu <target>   - создать run-qemu.sh"
    echo "  ./build/build.sh run-local        - локальный demo RanD OS"
}

cmd="${1:-help}"
shift || true
case "$cmd" in
    rootfs) [ $# -ge 1 ] || { usage; exit 1; }; build_rootfs "$1" ;;
    qemu)   [ $# -ge 1 ] || { usage; exit 1; }; make_run_script "$1" ;;
    run-local) run_local ;;
    help|*) usage ;;
esac
