#!/bin/bash
# cdget.sh NAME...: the x86 files of the XP CD by name (kernel32.dll), expanded into scratch/x86/cd; with CLOSE=1
# the DLLs they import too, until nothing is missing (those the x86 build makes itself are not taken).
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
. $PIXP_REPO/build/local.conf
D=$PIXP_BUILD/tmp/x86cd; mkdir -p $D; cd $D || exit 1
OWN=" ntdll.dll kernel32.dll user32.dll gdi32.dll "
get() { local n=$(echo "$1" | tr a-z A-Z) l=$(echo "$1" | tr A-Z a-z); [ -f $l ] && return 0
  case " $OWN " in *" $l "*) return 0 ;; esac
  local c=${n%?}_; rm -rf t; mkdir t
  if 7z e -y -ot "$XPISO" "I386/$c" > /dev/null 2>&1 && [ -f t/$c ]; then (cd t && 7z e -y $c > /dev/null 2>&1; rm -f $c); f=$(ls t | head -1); [ -n "$f" ] && mv "t/$f" $l
  elif 7z e -y -ot "$XPISO" "I386/$n" > /dev/null 2>&1 && [ -f t/$n ]; then mv t/$n $l; fi
  rm -rf t; [ -f $l ] && echo "got $l" || { echo "NOT ON CD: $l"; return 1; }; }
for n; do get "$n"; done
[ "${CLOSE:-0}" = 1 ] || exit 0
while :; do
  need=$(docker run --rm -v $D:/d:ro pixp-clang bash -c 'for f in /d/*.dll /d/*.drv /d/*.exe; do [ -f $f ] && llvm-readobj --coff-imports $f 2>/dev/null | grep "^  Name:" | awk "{print tolower(\$2)}"; done | sort -u')
  more=0; for l in $need; do [ -f $l ] && continue; case " $OWN " in *" $l "*) continue ;; esac; get $l && more=1; done
  [ $more = 1 ] || break
done
ls $D | wc -l
