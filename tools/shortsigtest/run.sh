#!/usr/bin/env bash
# run.sh: the port's shortsig (ported/base/ntsetup/pidgen/lib/shortsig, the verification of the
# product keys' signatures) against the x86 objects of the XP tree's shortsig.lib, on the host: both
# compiled or converted for i386 into one freestanding program (harness.c), compared function by
# function on the public keys of pidgen.dll (the BINK resources, the .pub files of the tree) and random
# data. Needs gcc with -m32 code generation, binutils (objcopy, ld), xxd; no 32-bit libc.
#   tools/shortsigtest/run.sh [XPTREE]          (default /run/media/dani/BigDisk/pixp-build/XPSP1)
set -euo pipefail
X=${1:-/run/media/dani/BigDisk/pixp-build/XPSP1}
T=$(cd "$(dirname "$0")" && pwd); SS=$T/../../ported/base/ntsetup/pidgen/lib/shortsig
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
cd "$W"; mkdir -p obj/i386; ar x "$X/base/ntsetup/pidgen/lib/i386/shortsig.lib"
for f in 00010 00019 00008 00009 00044 00045 00000 00001; do xxd -i -n key$f "$X/base/ntsetup/pidgen/pidgen/$f.pub"; done |
  sed 's/^unsigned char \(key[0-9]*\)\[\] = {/unsigned char \1[] __attribute__((aligned(4))) = {/' > keys.h
# the x86 objects as ELF: their symbols renamed x86_* (GAS takes no @ in a name) and made global, the
# CodeView sections dropped, the PC-relative addends made ELF's (fixpc32.pl)
R=; G=; for s in ShortSigVerifySig@16 ShortSigHash@24 PlausiblePubkey@8 ecdw_on_curve@24 ecdw_addition@28 ecdw_exponentiation@32 \
  p_mulmod@20 p_divmod@24 A_SHAInit@4 A_SHAUpdate@12 A_SHAFinal@8 CryptVerifySig@24 CryptGetKeyLens@12 ShortSigKeySizes@12 SSRetcodeFromShortSigRetcode@4; do
  b=${s%@*}; R="$R --redefine-sym _$s=x86_$b"; G="$G --globalize-symbol=x86_$b"; done
for o in sigver shortver; do objcopy -O elf32-i386 -R '.debug$S' -R '.debug$F' -R '.debug$T' $R obj/i386/$o.obj t.o; objcopy $G t.o ${o}_x86.o; perl "$T/fixpc32.pl" ${o}_x86.o; done
F="-m32 -ffreestanding -nostdlib -static -fno-pic -no-pie -fno-stack-protector -O1 -I$T/inc -I$SS -I$X/base/ntsetup/pidgen/inc"
for c in sigver shortver sigkeyg; do gcc $F -c "$SS/$c.c" -o my_$c.o; done
gcc $F -I. -c "$T/harness.c" -o harness.o
ld -m elf_i386 -static -e _start -o harness harness.o my_sigver.o my_shortver.o my_sigkeyg.o sigver_x86.o shortver_x86.o
./harness
