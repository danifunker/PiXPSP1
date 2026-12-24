#!/usr/bin/env bash
# build.sh: the project's own QEMU, built as the tests expect it: QEMU 11.1.1 for aarch64 with user networking
# (slirp), with the changes of this directory (README): the PCI Express bridge and USB 3 host of the Raspberry
# Pi 4 model, and the DWC2 fix. tools/pi4/run.sh and the scripts of scripts/hardware use the result,
# $PIXP_BUILD/qemu-slirp/build/qemu-system-aarch64, when it is there, and the system's QEMU otherwise.
#
#   build/qemu/build.sh                     from $PIXP_BUILD/qemu-slirp/qemu-11.1.1.tar.xz (put it there), or
#   QEMU_TARBALL=FILE build/qemu/build.sh   from another copy of the release tarball
#   QEMU_SRC=DIR build/qemu/build.sh        from an unpacked, unchanged source tree of the release (copied)
#   QEMU_FETCH=1 build/qemu/build.sh        download the tarball from download.qemu.org first
#   QEMU_OUT=DIR                            another place than $PIXP_BUILD/qemu-slirp
#   CJ=N                                    compile jobs (default: the number of processors)
#
# The patches must apply cleanly: a tree that already has them is refused. Needs what QEMU needs to build
# (a C compiler, python3, ninja, pkg-config, glib, pixman, libslirp development files).
# Log: $PIXP_BUILD/logs/qemu-build-DATE.log
set -uo pipefail
H="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
R="$(cd "$H/../.." && pwd)"
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PIXP_BUILD=${PIXP_BUILD:-$HOME/pixp-build}
V=11.1.1
OUT=${QEMU_OUT:-$PIXP_BUILD/qemu-slirp}
mkdir -p "$OUT" "$PIXP_BUILD/logs"
LOG=$PIXP_BUILD/logs/qemu-build-$(date +%Y%m%d-%H%M%S).log
say() { echo "$(date +%H:%M:%S) $*" | tee -a "$LOG"; }
S=$OUT/src
[ ! -e "$S" ] || { say "there is a source tree at $S already: remove it to build again"; exit 1; }
if [ -n "${QEMU_SRC:-}" ]; then
    [ -f "$QEMU_SRC/configure" ] && [ "$(cat "$QEMU_SRC/VERSION" 2> /dev/null)" = $V ] || { say "QEMU_SRC=$QEMU_SRC is not a QEMU $V source tree"; exit 1; }
    [ ! -f "$QEMU_SRC/hw/arm/bcm2711_pcie.c" ] || { say "QEMU_SRC already has the project's changes (hw/arm/bcm2711_pcie.c): give an unchanged tree"; exit 1; }
    say "copying the source tree $QEMU_SRC"
    mkdir -p "$S" && (cd "$QEMU_SRC" && tar cf - --exclude=./build --exclude='*.orig' --exclude='*.rej' .) | (cd "$S" && tar xf -) || exit 1
else
    TB=${QEMU_TARBALL:-$OUT/qemu-$V.tar.xz}
    if [ ! -f "$TB" ] && [ "${QEMU_FETCH:-0}" = 1 ]; then
        say "downloading qemu-$V.tar.xz"
        curl -fL -o "$TB" "https://download.qemu.org/qemu-$V.tar.xz" >> "$LOG" 2>&1 || { say "the download failed"; exit 1; }
    fi
    [ -f "$TB" ] || { say "no $TB: put the release tarball there, or QEMU_TARBALL=, QEMU_SRC= or QEMU_FETCH=1"; exit 1; }
    say "unpacking $TB (sha256 $(sha256sum "$TB" | cut -d' ' -f1))"
    mkdir -p "$S" && tar xf "$TB" -C "$S" --strip-components=1 || exit 1
fi
cd "$S" || exit 1
for p in "$H"/*.patch; do
    say "patch $(basename "$p")"
    patch -p1 --forward < "$p" >> "$LOG" 2>&1 || { say "$(basename "$p") did not apply: see the log"; exit 1; }
done
cp "$H/bcm2711_pcie.c" hw/arm/bcm2711_pcie.c || exit 1
cp "$H/dev-pixpcam.c" hw/usb/dev-pixpcam.c || exit 1
cp "$H/pixp_vmw.c" target/arm/pixp_vmw.c || exit 1
mkdir -p "$OUT/build" && cd "$OUT/build" || exit 1
say "configure"
"$S/configure" --prefix="$OUT/inst" --target-list=aarch64-softmmu --enable-slirp --enable-download --disable-docs --disable-werror >> "$LOG" 2>&1 ||
    { say "configure failed: see the log"; exit 1; }
say "build"
ninja -j "${CJ:-$(nproc)}" >> "$LOG" 2>&1 || { say "the build failed: see the log"; exit 1; }
[ -x "$OUT/build/qemu-system-aarch64" ] || { say "no qemu-system-aarch64 was made"; exit 1; }
say "built $OUT/build/qemu-system-aarch64: $("$OUT/build/qemu-system-aarch64" --version | head -1)"
"$OUT/build/qemu-system-aarch64" -M help | grep -q "^raspi4b" && say "machine raspi4b present" || { say "no raspi4b machine in the result"; exit 1; }
"$OUT/build/qemu-system-aarch64" -M virt -netdev help 2>&1 | grep -qx "user" && say "user networking (slirp) present" || { say "no user networking in the result (libslirp development files?)"; exit 1; }
strings "$OUT/build/qemu-system-aarch64" | grep -q "vl805" && say "the Pi 4 PCI Express bridge and USB 3 host present" || { say "the project's Pi 4 changes are not in the result"; exit 1; }
