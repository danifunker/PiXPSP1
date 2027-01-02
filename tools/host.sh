#!/bin/bash
# host.sh TOOL ARG...: run an NT build tool (obj/host/TOOL.EXE, tools/make-tools.sh) on
# the 32-bit ARM Wine of the build image. The tools take / for a switch: an absolute
# path, alone or after an option (-I/abs, -o/abs), goes to them in DOS form (Z:\abs).
H=${NTROOT:-/work}/RASPI/obj/host
export WINEPREFIX=/opt/wine32 WINEDEBUG=-all
# (the services and drivers Wine starts with its first program are of no use to the tools, and took 2.5 of the
# 6 seconds of that start: set not to start, once in a container, before its server runs)
if [ ! -e $WINEPREFIX/.noservices ] && : > $WINEPREFIX/.noservices; then
    perl -0777 -i -pe 's/(\[System\\\\(?:CurrentControlSet|ControlSet001)\\\\Services\\\\(?:PlugPlay|winebus|wineusb|winehid|winexinput|MountMgr|RpcSs|SCardSvr|StiSvc|Winmgmt|BITS|EventLog|FontCache[^\\\]]*|MSIServer|Spooler|TermService|wuauserv|hidusb|input|mouhid|kbdhid)\][^\[]*?"Start"=dword:)0000000[0-3]/${1}00000004/gi' $WINEPREFIX/system.reg
fi
/usr/lib/wine/wineserver32 -p 2>/dev/null
t=$1; shift
dos() { printf 'Z:%s' "$1" | tr / '\\'; }
abs() { [ "$(dirname "$1")" != / ] && [ -d "$(dirname "$1")" ]; }
for a; do
    shift
    case $a in
    /dev/null) a=NUL ;;
    /*) abs "$a" && a=$(dos "$a") ;;
    -*) p=$(printf '%s' "$a" | sed -nE 's#^-[A-Za-z_]+:?(/.*)$#\1#p'); [ -n "$p" ] && abs "$p" && a="${a%"$p"}$(dos "$p")" ;;
    esac
    set -- "$@" "$a"
done
# (the emulator the ARM Wine runs on aborts now and then on an assertion of its own, "thumb_tr_translate_insn",
# before the tool has done anything: status 134. The tool is then run again, five times at most; any other
# status is the tool's own and is handed on. The tools read files, not standard input, so a second run is safe.)
for try in 1 2 3 4 5; do
    /usr/lib/wine/wine $H/$(echo $t | tr a-z A-Z).EXE "$@"; st=$?
    [ $st -eq 134 ] || exit $st
done
exit $st
