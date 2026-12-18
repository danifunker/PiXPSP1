#!/bin/bash
# closure.sh COMPONENT...: build components for ARM64 with what they need: a component whose log names
# libraries that are not built yet ("not built yet: x.lib (Path)") has the components of those paths built
# first (by the names of build/xp-components.lst, whatever their case), then is built again. One line a
# build in out/closure.txt; names that could not be resolved in out/closure-unknown.txt.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
SP=$PIXP_SCRIPTS/build; R=$PIXP_REPO
LIST=$R/build/xp-components.lst
declare -A DONE TRIES
: > $PIXP_LOGS/build/arm64/closure-unknown.txt
resolve() { # a path as a log names it -> the component of the list
  local p; p=$(echo "$1" | tr 'A-Z\\' 'a-z/')
  grep -i -x -m1 "$p" $LIST || grep -i -m1 "^$p/daytona$" $LIST || grep -i -m1 "^$p/" $LIST
}
build() { # COMPONENT DEPTH
  local c=$1 d=$2 o dep comp again=0
  [ -n "${DONE[$c]:-}" ] && return
  [ "$d" -gt 12 ] && return
  TRIES[$c]=$(( ${TRIES[$c]:-0} + 1 ))
  o=$PIXP_LOGS/build/arm64/$(echo "$c" | tr / _).out
  echo "$(printf '%*s' $d '')$(bash $SP/lib.sh arm64 $c 2>&1 | head -1 | cut -c1-230)" >> $PIXP_LOGS/build/arm64/closure.txt
  while read -r dep; do
    comp=$(resolve "$dep")
    if [ -z "$comp" ]; then echo "$c: $dep" >> $PIXP_LOGS/build/arm64/closure-unknown.txt; continue; fi
    [ "$comp" = "$c" ] && continue
    if [ -z "${DONE[$comp]:-}" ]; then build "$comp" $((d + 1)); again=1; fi
  done < <(grep -o "not built yet: [^ ]* ([^)]*)" $o | sed 's/.*(\(.*\))/\1/' | sort -u)
  grep -o "not built yet: [^ ]*\.lib *$" $o | sort -u | sed "s|^|$c: |" >> $PIXP_LOGS/build/arm64/closure-unknown.txt
  DONE[$c]=1
  if [ $again = 1 ] && [ ${TRIES[$c]} -lt 3 ]; then
    unset "DONE[$c]"; build "$c" "$d"
  fi
}
: > $PIXP_LOGS/build/arm64/closure.txt
for c in "$@"; do build "$c" 0; done
echo "closure done" >> $PIXP_LOGS/build/arm64/closure.txt
