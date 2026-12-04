#!/usr/bin/env bash
# Build the x86 test programs of arm!32 (ported/base/arm32/test/*.c) with clang and lld of the image
# pixp-clang (make-arm32lib.sh): programs for the x86 with no C library, importing kernel32.dll by the
# names of kernel32.def (and the 64-bit arithmetic of ntdll.dll: ntdll.def).   obj/xp/arm32test/NAME.exe
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
T="$(cd .. && pwd)"
mkdir -p "$T/obj/xp/arm32test"
docker run --rm --user "$(id -u):$(id -g)" -v "$T":/r -w /r/ported/base/arm32/test pixp-clang bash -c '
O=/r/obj/xp/arm32test
llvm-dlltool -m i386 -k -d kernel32.def -l $O/kernel32.lib || exit 1
llvm-dlltool -m i386 -k -d ntdll.def -l $O/ntdll.lib || exit 1
llvm-dlltool -m i386 -k -d user32.def -l $O/user32.lib || exit 1
llvm-dlltool -m i386 -k -d gdi32.def -l $O/gdi32.lib || exit 1
for f in *.c; do n=${f%.c}
    clang --target=i686-windows-msvc -O1 -ffreestanding -fno-stack-protector -mno-stack-arg-probe -nostdinc -isystem $(clang -print-resource-dir)/include -c $f -o $O/$n.obj || exit 1
    lld-link /nologo /machine:x86 /subsystem:console,4.0 /entry:start /nodefaultlib /fixed:no /out:$O/$n.exe $O/$n.obj $O/kernel32.lib $O/ntdll.lib $O/user32.lib $O/gdi32.lib || exit 1
    echo "   wrote obj/xp/arm32test/$n.exe"
done'
