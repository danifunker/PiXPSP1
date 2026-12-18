#!/bin/bash
# restamp.sh: give every image of the ARM64 mirror the subsystem version and the misc debug record its build
# sets (ntver IMAGE 5.01 of build/msvc.sh). For the images linked before 2026-12-06, when tools/pe2img took
# no PE32+ image and the step failed unseen: they kept the linker's 6.02, which the kernel refuses to run
# once its own image says 5.01.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
cd $PIXP_BUILD/work64/RASPI/build && . ./arch.sh
W=$(cd ../.. && pwd)
docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W":/work -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
. ./msvc.sh
n=0; f=0
for i in /work/RASPI/obj/xp/image/* /work/RASPI/obj/xp/kernel/mp/ntkrnlmp.exe /work/RASPI/obj/xp/kernel/up/ntoskrnl.exe; do
  case $(echo "$i" | tr A-Z a-z) in *.pdb|*.map|*.err|*.def|*.unresolved|*.lib|*.exp|*.sld|*.wine-files) continue ;; esac
  [ -f "$i" ] || continue
  [ "$(head -c 2 "$i")" = MZ ] || continue
  if ntver "$i" 5.01 > /dev/null 2>&1; then n=$((n+1)); else f=$((f+1)); echo "failed: $i"; fi
done
echo "stamped $n, failed $f"
'
