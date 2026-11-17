#!/bin/bash
# portdir.sh DIR: the directory of the port's versions of the files of an NT directory (lower
# case). The XP SP1 tree (/work/nt/<path>) is the port's own tree: base\ntos goes to kernel/,
# base\boot to boot/, base\hals to hal/, drivers\raspi (the drivers of the Pi, which the port alone
# has) to drivers/, the rest to ported/<path>. The NT 4.0 tree, which the
# port still takes some files from (the firmware's bases, soundlib, oleaut32...), goes to
# ported/nt4/<path>: /work/private/<path>, the C run-time of Visual C++ (sdktools\vctools\crt)
# to crt/<path>, and /work/public/<path> to ported/nt4/public/<path>.
R=/work/RASPI
l() { echo "$1" | tr A-Z a-z; }
case $1 in
/work/nt/*)
    p=$(l "${1#/work/nt/}")
    case $p in
    base/ntos|base/ntos/*) echo $R/kernel${p#base/ntos} ;;
    base/boot|base/boot/*) echo $R/boot${p#base/boot} ;;
    base/hals|base/hals/*) echo $R/hal${p#base/hals} ;;
    drivers/raspi|drivers/raspi/*) echo $R/drivers${p#drivers/raspi} ;;
    *) echo $R/ported/$p ;;
    esac ;;
/work/public/*) echo $R/ported/nt4/public/$(l "${1#/work/public/}") ;;
*)
    p=$(l "${1#/work/private/}")
    case $p in
    sdktools/vctools/crt/*) echo $R/crt/${p#sdktools/vctools/crt/} ;;
    *) echo $R/ported/nt4/$p ;;
    esac ;;
esac
