#!/usr/bin/env bash
# Build a module of Wine (LGPL; its tree beside the NT trees, pixp-build/../src/wine, never in this
# repository) with Microsoft C for ARM, for a file of the system that no Microsoft tree has the
# source of (cabinet.dll, the script engines, the cryptographic providers): the same exports, so a
# drop-in for the original. Its sources are those of its Makefile.in, compiled against Wine's own
# headers (include/, and its C run-time headers), its exports those of its .spec (tools/winespec.pl),
# its entry and debug channel support Wine's winecrt0; it links the import libraries of the port
# (obj/xp/lib) for the DLLs of its IMPORTS, and the C run-time DLL the port has.
#
# Usage:  build/make-winelib.sh dlls/cabinet [LIBS-OF-WINE...]     # LIBS: libs/zlib, compiled in
#         -> obj/xp/image/NAME.dll (or .exe), obj/xp/lib/NAME.lib
#         ONLY="fdi.c" ...  those sources alone, their messages shown (of a library: ONLY="libs/xml2/xmlIO.c")
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
MOD=${1:?usage: make-winelib.sh dlls/NAME [libs/NAME...]}; shift
# (the tree of Wine: the files of it the repository carries, third_party/wine (tools/wine-vendor.sh puts
# there what a module is built of, the headers widl and bison made included: VENDORED, nothing is
# generated), or WINE, a whole tree, src/wine beside the NT trees (build/get-wine.sh))
VENDORED=
if [ -z "${WINE:-}" ] && [ -d ../third_party/wine/$MOD ]; then WINE=$(cd ../third_party/wine && pwd); WINEGEN=$WINE/gen; VENDORED=1; fi
# (the link of the build directory, build/set-trees.sh, by the place it leads to: wine-gen and wine-build are beside
# the tree; else src/wine beside the build directory, as before 2026-11-27)
[ -n "${WINE:-}" ] || { [ -e "$W/../wine" ] && WINE=$(readlink -f "$W/../wine"); }
WINE=${WINE:-$(cd "$W/../.." && pwd)/src/wine}
# (the headers widl makes of the .idl of its include/, for ARM: made once with the widl of a native build of
# Wine, src/wine-gen/include)
WINEGEN=${WINEGEN:-$(dirname "$WINE")/wine-gen}
[ -d "$WINE/$MOD" ] || { echo "make-winelib: no $WINE/$MOD"; exit 1; }

# What the module makes of its own sources before it compiles, as the makefiles of Wine do (tools/makedep.c),
# with the tools of the host, into src/wine-gen/mod/MOD: of an .idl what its "#pragma makedep" lines name
# (its header always; _r.res its registration, _t.res and _l.res its type library, _i.c, _p.c, _c.c, _s.c),
# by the widl of the native build of Wine (build/get-wine.sh); of a .y its parser, by bison.
WIDL=${WIDL:-$(dirname "$WINE")/wine-build/tools/widl/widl}
# (what widl makes depends on the machine: the proxies and stubs, the type libraries. Those of ARM64 are in
# mod64 and tlb64 beside mod and tlb; the headers, wine-gen/include, are the same for both)
# (RISC-V 64 uses those of ARM64: widl does not know the processor, and the two have the same types and layouts)
case $PIXP_ARCH in arm64|riscv64) WTGT=aarch64-windows GSUF=64 ;; *) WTGT=arm-windows GSUF= ;; esac
GENM=$WINEGEN/mod$GSUF/$MOD
# (a vendored module the repository has nothing generated of for this machine: scrrun, wshom, scrobj and the two
# script hosts were vendored from the ARM64 mirror alone, gen/mod64, and did not build for 32-bit ARM,
# 2026-12-24. Generated then as for a whole tree, with the widl and the stdole2.tlb beside that tree; the result,
# third_party/wine/gen/mod of the mirror, is to be copied to the repository.)
FULL=$(dirname "$(readlink -f "$W/../wine" 2>/dev/null || echo /nonexistent/wine)"); XL=
if [ -n "$VENDORED" ] && [ -z "$(ls "$GENM"/*.h 2>/dev/null)" ] && [ -n "$(ls "$WINE/$MOD"/*.idl "$WINE/$MOD"/*.y 2>/dev/null; sed -n "s/^PARENTSRC[ \t]*=//p" "$WINE/$MOD/Makefile.in")" ] && [ -x "$FULL/wine-build/tools/widl/widl" ]; then
    WIDL=$FULL/wine-build/tools/widl/widl; XL="-L$FULL/wine-gen/tlb$GSUF -I$FULL/wine/include -I$FULL/wine-gen/include"; GENV=1
    echo "   generating gen/mod$GSUF/$MOD of the vendored tree (copy it to the repository)"
fi
if [ -z "$VENDORED" ] || [ -n "${GENV:-}" ]; then
rm -rf "$GENM"; mkdir -p "$GENM" "$WINEGEN/tlb$GSUF"
widl() { "$WIDL" -b $WTGT -I"$WINE/$MOD" -I"$GENM" -I"$WINE/include" -I"$WINEGEN/include" -L"$WINEGEN/tlb$GSUF" $XL -D__WINESRC__ "$@"; }
# (the type library the others import: stdole2.tlb)
[ -s "$WINEGEN/tlb$GSUF/stdole2.tlb" ] || "$WIDL" -b $WTGT -I"$WINE/include" -I"$WINEGEN/include" -D__WINESRC__ -t -o "$WINEGEN/tlb$GSUF/stdole2.tlb" "$WINE/dlls/stdole2.tlb/stdole2.idl" 2> /dev/null || true
SRCS=$(sed -e ':a' -e '/\\$/N; s/\\\n//; ta' "$WINE/$MOD/Makefile.in" | sed -n 's/^\(SOURCES\|C_SRCS\|IDL_SRCS\|BISON_SRCS\)[ \t]*=[ \t]*//p' | tr -s ' \t\n' ' ')
# (a source the module takes of the directory its PARENTSRC names: ihost.idl of cscript, which is in wscript)
HPAR=$(sed -n 's/^PARENTSRC[ \t]*=[ \t]*//p' "$WINE/$MOD/Makefile.in" | tr -d ' \t\r')
MSRC=$WINE/$MOD
for s in $SRCS; do
    b=${s%.*}; mkdir -p "$(dirname "$GENM/$s")"
    MSRC=$WINE/$MOD; [ -f "$MSRC/$s" ] || [ -z "$HPAR" ] || MSRC=$WINE/$MOD/$HPAR
    case $s in
    *.idl)
        widl -o "$GENM/$b.h" "$MSRC/$s" 2> "$GENM/widl.err" || echo "   no header of $s: $(head -1 "$GENM/widl.err")"
        for k in $(sed -n 's/^#pragma makedep //p' "$MSRC/$s"); do
            case $k in register) o=_r.res ;; regtypelib) o=_t.res ;; typelib) o=_l.res ;; ident) o=_i.c ;; proxy) o=_p.c ;; client) o=_c.c ;; server) o=_s.c ;; *) continue ;; esac
            widl -o "$GENM/$b$o" "$MSRC/$s" 2> "$GENM/widl.err" || echo "   no $b$o: $(head -1 "$GENM/widl.err")"
        done
        # (32-bit: an integer the size of a pointer is a long in the format strings. widl names it FC_INT3264, which XP's
        # 32-bit rpcrt4 does not know, as MIDL never writes it there: a returned EXCEPINFO or DISPPARAMS ended with
        # RPC_S_INTERNAL_ERROR, 2026-12-28)
        [ -n "$GSUF" ] || for f in "$GENM/$b"_[pcs].c; do [ ! -f "$f" ] || sed -i 's|0xb8,\([ \t]*\)/\* FC_INT3264 \*/|0x08,\1/* FC_LONG */|; s|0xb9,\([ \t]*\)/\* FC_UINT3264 \*/|0x09,\1/* FC_ULONG */|' "$f"; done ;;
    *.y) bison -o "$GENM/$b.tab.c" --defines="$GENM/$b.tab.h" "$MSRC/$s" 2> "$GENM/bison.err" || echo "   no parser of $s: $(grep -m1 error "$GENM/bison.err")" ;;
    # (of a .l its scanner, by flex, as tools/makedep.c names it: xslpattern.yy.c of msxml3)
    *.l) flex -o "$GENM/$b.yy.c" "$MSRC/$s" 2> "$GENM/flex.err" || echo "   no scanner of $s: $(head -1 "$GENM/flex.err")" ;;
    esac
done
# (and dlldata.c, the class factory and registration of the proxies, of all the .idl that have them:
# as the makefiles of Wine, widl --dlldata-only)
PX=$(for s in $SRCS; do case $s in *.idl) grep -q '^#pragma makedep.* proxy' "$WINE/$MOD/$s" 2>/dev/null && echo "${s%.idl}" ;; esac; done | tr '\n' ' ')
[ -z "$PX" ] || "$WIDL" --dlldata-only -o "$GENM/dlldata.c" $PX 2> "$GENM/widl.err" || echo "   no dlldata.c: $(head -1 "$GENM/widl.err")"
fi

# (a vendored parser that is not of its grammar: the port changed parser.y of jscript on 2026-12-15, the
# parsers vendored the day after were made of the unchanged one, and MMC's Extended view was empty again until
# 2026-12-25, with nothing saying so. Bison is run on every .y of a vendored module and its output compared
# with the vendored one, the #line directives aside, which name the places of the files; one that differs is
# replaced in this build tree and named, to be copied to the repository. tools/wine-parsers.sh does the same
# for all of them in the repository.)
if [ -n "$VENDORED" ] && [ -z "${GENV:-}" ] && command -v bison > /dev/null; then
    for y in "$WINE/$MOD"/*.y; do
        [ -f "$y" ] || continue
        b=$(basename "$y" .y); YT=$(mktemp -d)
        if (cd "$YT" && bison -o "$b.tab.c" --defines="$b.tab.h" "$y" 2> bison.err); then
            if ! cmp -s <(grep -v '^#line' "$YT/$b.tab.c") <(grep -v '^#line' "$GENM/$b.tab.c" 2> /dev/null); then
                mkdir -p "$GENM"; cp "$YT/$b.tab.c" "$YT/$b.tab.h" "$GENM/"
                echo "   PARSER MADE AGAIN: gen/mod$GSUF/$MOD/$b.tab.c was not of $b.y (tools/wine-parsers.sh puts it in the repository)"
            fi
        else echo "   no parser of $b.y: $(grep -m1 error "$YT/bison.err")"; fi
        rm -rf "$YT"
    done
fi

# (from a whole tree of Wine: the changes of the port, third_party/wine/patches, which the copies of the
# repository have applied already, are laid over the files they change, each a copy mounted in place of
# the file of the tree, which stays as Wine released it)
PMOUNTS=(); PDIRS=
if [ -z "$VENDORED" ]; then
    PT=$(mktemp -d); trap 'rm -rf "$PT"' EXIT
    PBAD=
    for p in $(grep -v "^#" ../third_party/wine/patches/series | sed "s|^|../third_party/wine/patches/|"); do
        [ -f "$p" ] || continue
        for f in $(sed -n 's|^+++ b/\([^[:space:]]*\).*|\1|p' "$p"); do
            # (a file the patch adds, author.c of jscript: a file that is not in the tree cannot be mounted
            # into it, so the whole directory is copied and mounted in place of the tree's)
            if [ ! -f "$WINE/$f" ]; then
                d=$(dirname "$f"); [ -d "$WINE/$d" ] || continue
                case " $PDIRS " in *" $d "*) ;; *) mkdir -p "$PT/$d"; cp -n "$WINE/$d"/* "$PT/$d/" 2> /dev/null; PDIRS="$PDIRS $d" ;; esac
                continue
            fi
            mkdir -p "$PT/$(dirname "$f")"; [ -f "$PT/$f" ] || cp "$WINE/$f" "$PT/$f"
        done
        patch -s -p1 -d "$PT" < "$p" > /dev/null 2>&1 || { echo "   $(basename "$p") does not apply to this tree of Wine"; PBAD=1; }
    done
    # (a module built without a change of the port is not the module of the port: that was a line in a log,
    # and four modules were built for weeks without the fix of a hang)
    [ -z "$PBAD" ] || { echo "make-winelib: patches of third_party/wine/patches do not apply to $WINE; nothing built"; exit 1; }
    for d in $PDIRS; do PMOUNTS+=(-v "$PT/$d":"/work/wine/$d":ro); done
    for f in $(cd "$PT" && find . -type f ! -name "*.orig" ! -name "*.rej" | sed 's|^\./||'); do
        case " $PDIRS " in *" $(dirname "$f") "*) continue ;; esac
        PMOUNTS+=(-v "$PT/$f":"/work/wine/$f":ro)
    done
fi

# (/nt35: the trees the edit scripts of the port are made over, which msvc.sh applies; without it the ARC
# kit was "not there", a line in a log until msvc.sh made that an error, 2026-12-30, and then no module of
# Wine built in a mirror that had not applied that script before)
docker run --rm -e CJ="${CJ:-4}" -e MOD="$MOD" -e XLIBS="$*" -e ONLY="${ONLY:-}" -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro \
    -v "$WINE":/work/wine:ro "${PMOUNTS[@]}" -v "$WINEGEN":/work/winegen:ro -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. ./msvc.sh
WS=/work/wine D=/work/wine/$MOD T=/tmp/winelib IL=/work/RASPI/obj/xp/lib IMG=/work/RASPI/obj/xp/image
rm -rf $T; mkdir -p $T $IMG $IL
# the Makefile.in of the module: a variable of it, its continuation lines joined
mkvar() { sed -e ":a" -e "/\\\\\$/N; s/\\\\\\n//; ta" $D/Makefile.in | sed -n "s/^$1[ \t]*=[ \t]*//p" | tr -s " \t" " "; }
MODULE=$(mkvar MODULE | tr -d " "); NAME=${MODULE%.*}; EXT=${MODULE##*.}
SOURCES=$(mkvar SOURCES); [ -n "$SOURCES" ] || SOURCES=$(mkvar C_SRCS)
IMPORTS="$(mkvar IMPORTS) $(mkvar DELAYIMPORTS)"
echo ">> $MOD ($MODULE of Wine $(cat $WS/VERSION | sed "s/.* //"))"
# (the machine: its defines, and the C run-time libraries an image links, the import library of msvcrt.dll
# and the C run-time of ntdll for what that lacks; the ARM64 build has both among the libraries of the port)
ADEF="-D_ARM_ -D__arm__" UCRT=/work/RASPI/obj/um/msvcrt.lib KCRT=/work/RASPI/obj/libcntpr.lib
if [ "${PIXP_ARCH:-arm}" = arm64 ]; then ADEF="-D_ARM64_ -D__aarch64__" UCRT=$IL/msvcrt.lib KCRT=$IL/libcntpr.lib; fi
# (RISC-V has no libcntpr.lib: the libraries it is made of, as build/make-xplib.sh links them)
if [ "$PIXP_ARCH" = riscv64 ]; then
    ADEF="-D_RISCV64_" UCRT=$IL/msvcrt.lib KCRT=
    for l in crtw32/string crtw32/convert crtw32/hack crtw32/helper crtw32/misc crtw32/startup crtw32/stdio fpw32/tran; do
        [ ! -f $IL/base/crts/$l/nt/${l##*/}.lib ] || KCRT="$KCRT $IL/base/crts/$l/nt/${l##*/}.lib"
    done
fi
# the options: as the images of the port (no default libraries, Thumb-2), the headers of Wine, its
# sources marked as such, no trace messages. Errors, fixmes and warnings stay (WINE_NO_DEBUG_MSGS, set here
# until 2026-12-19, removed fixmes and warnings as well, though this said they stayed: no module of the port ever
# printed a FIXME). winecrt0 prints them to stderr, or to the file PIXP_WINELOG names; the warn channel is off
# unless WINEDEBUG turns it on.
GM=/work/winegen/mod/$MOD; [ "$BITS" = 64 ] && GM=/work/winegen/mod64/$MOD
INC="-I$D -I$GM -I$WS/include -I/work/winegen/include -I$WS/include/msvcrt"
for l in $XLIBS; do INC="$INC -I$WS/$l"; done
DEFS="-D__WINESRC__ $ADEF -D_WIN32_WINNT=0x0501 -DWINE_NO_TRACE_MSGS -D_MSVCR_VER=0 -D_CRTIMP= -DWINE_UNICODE_NATIVE -D__WINE_PE_BUILD"
# (and the EXTRADEFS of a program: cscript.exe is wscript.exe compiled with -DCSCRIPT_BUILD, and without it
# was the windowed host under the other name: its Echo was a message box. Not of a DLL so far: those the port
# builds were all made without theirs.)
case $MOD in programs/*) DEFS="$DEFS $(mkvar EXTRADEFS)" ;; esac
# (what the configure of Wine gives the users of one of its libraries: ZLIB_PE_CFLAGS)
for l in $XLIBS; do case $l in libs/zlib) DEFS="$DEFS -DFAR= -DZ_SOLO" ;; esac; done
# (TOMCRYPT_PE_CFLAGS, and the EXTRADEFS of the library itself: its sources and those of rsaenh; the
# byte order said, which its header knows of the compilers of GNU for ARM only)
# (XML2_PE_CFLAGS and XSLT_PE_CFLAGS, of libxml2 and libxslt, which msxml3 is built of; XSLT_PE_CFLAGS includes
# those of libxml2, as the configure of Wine has XSLT require XML2)
for l in $XLIBS; do case $l in libs/xml2) INC="$INC -I$WS/libs/xml2/include"; DEFS="$DEFS -DLIBXML_STATIC" ;; libs/xslt) INC="$INC -I$WS/libs/xslt/libxslt -I$WS/libs/xslt"; DEFS="$DEFS -DLIBXSLT_STATIC" ;; esac; done
for l in $XLIBS; do case $l in libs/tomcrypt)INC="$INC -I$WS/libs/tomcrypt/src/headers"; DEFS="$DEFS -DLTC_NO_PROTOTYPES -DLTC_SOURCE -DLTC_NO_TEST -DMP_32BIT= -DENDIAN_LITTLE -DENDIAN_32BITWORD" ;; esac; done
# (no intrinsic functions: the C run-time headers of Wine define some of those the compiler has built in)
OPT="-nologo -c -O2 -Oi- -Zl -Gy -GS- -W0 -Zc:wchar_t- -FI/work/RASPI/tools/wine/winecompat.h"
# (clang is told to be the compiler XP was built with, build/toolchains/clang/wrap.sh; Wine is written for a later one)
[ -z "$GAS" ] || OPT="$OPT -fms-compatibility-version=19.44 -U__STDC_VERSION__"
fail=0
cc() {   # cc SOURCE OBJECT
    cl $OPT -showIncludes $DEFS $INC -Fo$2 $1 > $2.err 2>&1 || { echo "   CC FAIL ${1#$WS/}: $(grep -m1 -E "(error|fatal error)( [A-Z]+[0-9]+|:)" $2.err | sed "s/.*[\\\\\\/]\\([^\\\\\\/]*([0-9]*)\\)/\\1/")"; return 1; }
}
PARENT=$(mkvar PARENTSRC | tr -d " ")
[ -z "$PARENT" ] || INC="$INC -I$D/$PARENT"
n=0
for s in $SOURCES; do
    case $s in *.c) ;; *) continue ;; esac
    # (a source of the Unix side of a module, "#pragma makedep unix": v4l.c of qcap; tools/wine/winecompat-unix.c)
    ! grep -q "^#pragma makedep unix" $D/$s 2>/dev/null || continue
    [ -z "$ONLY" ] || case " $ONLY " in *" $s "*) ;; *) continue ;; esac
    # (a source that is assembly written for GNU C inside C: the same for the assembler of Microsoft,
    # tools/wine/asm/MODULE/SOURCE.asm, in its place: thunks.c of oleaut32)
    a=/work/RASPI/tools/wine/asm/$NAME/$(basename ${s%.c}).asm
    # (that of the machine, when it is not 32-bit ARM: tools/wine/asm/MODULE/arm64/SOURCE.asm)
    [ "$A" = arm ] || a=/work/RASPI/tools/wine/asm/$NAME/$A/$(basename ${s%.c}).asm
    [ -z "$GAS" ] || a=${a%.asm}.s
    if [ -f $a ]; then ntas $T/$(basename ${s%.c}).obj $a && n=$((n + 1)) || fail=$((fail + 1)); continue; fi
    # (a source of the directory PARENTSRC names when the module has none of its own: cscript.exe is the sources
    # of wscript.exe compiled with another define)
    sd=$D; [ -f $D/$s ] || [ -z "$PARENT" ] || sd=$D/$PARENT
    cc $sd/$s $T/$(basename ${s%.c}).obj && n=$((n + 1)) || fail=$((fail + 1))
done
# (and the sources made of its .idl and .y, on the host: above)
# (dlldata.c with the defines the makefile gives it, dlldata_EXTRADEFS)
DEFS0=$DEFS
for s in $(ls $GM/*.c 2>/dev/null); do [ -z "$ONLY" ] || continue; DEFS=$DEFS0; [ $(basename $s) != dlldata.c ] || DEFS="$DEFS0 $(mkvar dlldata_EXTRADEFS)"; cc $s $T/$(basename ${s%.c}).obj && n=$((n + 1)) || fail=$((fail + 1)); done
DEFS=$DEFS0
# (the libraries of Wine the module compiles in: libs/zlib)
# (all its sources, those of its subdirectories too: libs/tomcrypt)
# (an external library of Wine, libs/..., without __WINESRC__, as its makefiles compile them: under it the headers
# of Wine forbid what such a library uses, strncpy in xmlIO.c of libxml2; a part of a module of Wine compiled in,
# dlls/gdi32/uniscribe, with it)
for l in $XLIBS; do case $l in libs/strmbase) DEFS=$DEFS0 ;; libs/*) DEFS=$(echo " $DEFS0 " | sed "s/ -D__WINESRC__ / /") ;; *) DEFS=$DEFS0 ;; esac; for s in $(cd $WS/$l && find . -name "*.c" | sed "s|^\./||" | sort); do [ -z "$ONLY" ] || case " $ONLY " in *" $l/$s "*) ;; *) continue ;; esac; mkdir -p $T/xl; cc $WS/$l/$s $T/xl/$(basename $l)_$(echo ${s%.c} | tr / _).obj && n=$((n + 1)) || fail=$((fail + 1)); done; done
# (as a library, of which the linker takes what the module refers to, as the makefiles of Wine link it:
# tomcrypt has algorithms rsaenh does not use, whose tests are not in the tree of Wine)
DEFS=$DEFS0
XL=; if ls $T/xl/*.obj > /dev/null 2>&1; then lib -nologo -out:$T/xlibs.lib $T/xl/*.obj > /dev/null 2>&1; XL=$T/xlibs.lib; fi
# (and winecrt0, the start-up library of the modules of Wine, as a library: the entry of a DLL or a
# program, the default DllMain and DllGetVersion, the debug channels; with the compatibility source of
# the port, tools/wine/winecompat.c. Those of its sources that are for other machines or for the Unix
# side of Wine are left out)
if [ -z "$ONLY" ]; then
    mkdir -p $T/crt0
    for s in $WS/dlls/winecrt0/*.c /work/RASPI/tools/wine/winecompat*.c; do
        case $(basename $s) in arm64ec.c|dll_soinit.c|exception.c|setjmp.c|unix_lib.c|exe16_entry.c|crt_dllmain.c|crt_fltused.c) continue ;; esac
        cl $OPT -showIncludes $DEFS $INC -Fo$T/crt0/$(basename ${s%.c}).obj $s > $T/crt0/$(basename ${s%.c}).err 2>&1 || echo "   (winecrt0: $(basename $s) not compiled: $(grep -v "^Note: including" $T/crt0/$(basename ${s%.c}).err | grep -m1 -E "error|fatal" | sed "s/.*[\\\\\\/]//" | cut -c1-100))"
    done
    lib -nologo -out:$T/winecrt0.lib $T/crt0/*.obj > /dev/null 2>&1
fi
[ -z "$ONLY" ] || { for e in $T/*.err $T/xl/*.err; do [ -s $e ] && { echo "--- $(basename $e .obj.err)"; grep -E "error" $e | head -${ERRS:-20} | sed "s/^Z:[^ ]*[\\\\\\/]//"; }; done; }
cat $T/*.err $T/xl/*.err $T/crt0/*.err 2>/dev/null | tr -d "\r" | tr "\\\\" / | sed -n "s|^Note: including file: *[A-Za-z]:/work/\\(wine[a-z]*/.*\\)|\\1|p" | sort -u > $IMG/$NAME.wine-files
echo "   $n compiled, $fail failed"
[ $fail -eq 0 ] && [ -z "$ONLY" ] || exit 1
# its resources
RES=
for s in $SOURCES; do
    case $s in *.rc) ;; *) continue ;; esac
    (cd $D && cl -nologo -E -showIncludes -DRC_INVOKED -D__WINESRC__ -I$D -I$WS/include -Tc $s 2>&1 > /dev/null | tr -d "\r" | tr "\\\\" / | sed -n "s|^Note: including file: *[A-Za-z]:/work/\\(wine[a-z]*/.*\\)|\\1|p" >> $IMG/$NAME.wine-files)
    (cd $D && rc -nologo -D__WINESRC__ -I$D -I$WS/include -fo $T/${s%.rc}.res $s) > $T/rc.err 2>&1 && RES="$RES $T/${s%.rc}.res" || echo "   no resources ($s: $(grep -m1 -iE "error|fatal" $T/rc.err | cut -c1-120))"
done
for s in $(ls $GM/*.res 2>/dev/null); do RES="$RES $s"; done
# its exports and its import library
DEFA=
# (the .spec by the name of the module without its extension, cabinet.spec, or with it where that is no .dll:
# wshom.ocx.spec. Not found by the second, wshom.ocx was linked with no export at all, and regsvr32 said so)
SPEC=$D/$NAME.spec; [ -f $SPEC ] || SPEC=$D/$MODULE.spec
if [ -f $SPEC ]; then
    perl /work/RASPI/tools/winespec.pl $SPEC $NAME > $T/$NAME.def
    # (no import library of msxml2 among the libraries: msxml2.lib of the SDK is the library of the GUIDs of
    # MSXML, enduser\stuff\msxml2, and nothing imports the DLL by name. The import library stood in its place
    # on 2026-11-26 and wmic.exe was left without CLSID_DOMDocument2)
    ILO=$IL; case $NAME in msxml2) ILO=$T ;; esac
    lib -nologo -machine:$MACH -def:$T/$NAME.def -name:$MODULE -out:$ILO/$NAME.lib > $T/implib.err 2>&1 || { cat $T/implib.err; exit 1; }
    [ $ILO != $IL ] || echo "   wrote obj/xp/lib/$NAME.lib (import library)"
    DEFA=-def:$T/$NAME.def
fi
# (the forwards of the .spec, NAME=DLL.ROUTINE: the linker writes one only when ROUTINE resolves, from an import
# library of DLL; one is made of the routines forwarded to it, which the DLL may export PRIVATE, outside its
# own: DllGetClassObject of msxml2, a forward to msxml3)
FWDL=
for d in $(sed -n "s/^ *[A-Za-z_0-9@?]*=\([A-Za-z_0-9]*\)\.[A-Za-z_0-9@?]*.*/\1/p" $T/$NAME.def 2>/dev/null | sort -u); do
    { echo "LIBRARY $d"; echo "EXPORTS"; sed -n "s/^ *[A-Za-z_0-9@?]*=$d\.\([A-Za-z_0-9@?]*\).*/    \1/p" $T/$NAME.def | sort -u; } > $T/fwd_$d.def
    lib -nologo -machine:$MACH -def:$T/fwd_$d.def -name:$d.dll -out:$T/fwd_$d.lib > $T/fwd_$d.err 2>&1 && FWDL="$FWDL $T/fwd_$d.lib"
done
# the import libraries of the port for what it imports, and the C run-time
LIBS=
for i in $IMPORTS kernel32 ntdll lz32; do
    case $i in "\$("*) continue ;; esac
    f=$(find $IL -maxdepth 1 -iname "$i.lib" | head -1)
    [ -n "$f" ] && LIBS="$LIBS $f" || echo "   not built yet: $i.lib"
done
# (and for what the module itself calls of the routines its .spec marks -import, tools/wine/imports.txt:
# an import library of them alone, by the DLL of XP that has each, which exports them outside its
# own import library: GetErrorInfo of ole32, PRIVATE in its .def)
for d in $(awk -v m=$NAME "tolower(\$1) == tolower(m) { print \$3 }" /work/RASPI/tools/wine/imports.txt | sort -u); do
    { echo "LIBRARY $d"; echo "EXPORTS"; awk -v m=$NAME -v d=$d "tolower(\$1) == tolower(m) && \$3 == d { print \"    \" \$2 }" /work/RASPI/tools/wine/imports.txt; } > $T/imports_$d.def
    lib -nologo -machine:$MACH -def:$T/imports_$d.def -name:$d.dll -out:$T/imports_$d.lib > $T/imports_$d.err 2>&1 && LIBS="$LIBS $T/imports_$d.lib"
done
# (the DLLs of DELAYIMPORTS loaded when first called, as Wine links them: -delayload of each the port has
# an import library of, with the helper of the port, base\delayload, ahead of the one in winecrt0)
DLF=; DLH=
for i in $(mkvar DELAYIMPORTS); do f=$(find $IL -maxdepth 1 -iname "$i.lib" | head -1); [ -z "$f" ] || DLF="$DLF -delayload:$i.dll"; done
[ -z "$DLF" ] || DLH=$(find $IL -maxdepth 1 -iname delayload.lib | head -1)
# (a program: the entry of winecrt0 for main, or with -municode of its EXTRADLLFLAGS the one for wmain, which
# in winecrt0 leads to wWinMain where the program has no wmain; the Windows subsystem with -mwindows)
EXEENT=__wine_spec_exe_entry; EXESUB=console
case " $(mkvar EXTRADLLFLAGS) " in *" -municode "*) EXEENT=__wine_spec_exe_wentry ;; esac
case " $(mkvar EXTRADLLFLAGS) " in *" -mwindows "*) EXESUB=windows ;; esac
case $EXT in exe) KIND="-entry:$EXEENT -subsystem:$EXESUB" ;; *) KIND="-dll -entry:__wine_spec_dll_entry -subsystem:windows" ;; esac
# (a module without a source of its own, msxml2 and usp10: lld does not take a "*.obj" that matches nothing)
OBJS=$(ls $T/*.obj 2> /dev/null)
link -nologo -machine:$MACH -release -opt:ref,noicf $KIND -nodefaultlib -version:5.01 -osversion:5.01 -debug -pdb:$IMG/$NAME.pdb -map:$IMG/$NAME.map \
     $DEFA -implib:$T/$NAME.implib.lib -out:$IMG/$MODULE -force:unresolved -force:multiple $DLF $OBJS $DLH $XL $T/winecrt0.lib $RES $LIBS $FWDL \
     $UCRT $KCRT > $T/link.err 2>&1
cp $T/link.err $IMG/$NAME.link.err
tr -d "\r" < $T/link.err | grep -E "LNK2001|LNK2019" | sed -E "s/.*unresolved external symbol ([^ ]+).*/\1/" | sort -u > $IMG/$NAME.unresolved
[ -z "$GAS" ] || sed -nE "s/^lld-link: (error|warning): (<root>: )?undefined symbol: (__declspec\(dllimport\) )?//p" $T/link.err | sort -u > $IMG/$NAME.unresolved
[ -s $IMG/$NAME.unresolved ] && echo "   unresolved: $(tr "\n" " " < $IMG/$NAME.unresolved | cut -c1-900)"
[ -s $IMG/$MODULE ] && { ntver $IMG/$MODULE 5.01 > /dev/null; echo "   wrote obj/xp/image/$MODULE"; } || { echo ">> LINK FAILED: no image (obj/xp/image/$NAME.link.err)"; exit 1; }
'
