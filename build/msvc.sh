# Microsoft C for ARM (MSVC 14.44, tenox7/msvc-arm32 under Wine): the compiler,
# assembler, librarian and linker of the NT build, with the options and defines
# makefile.def gives a RISC machine. Sourced by the build scripts in the
# container; the ARM gates of the sources come from ntsrc().
export MSVC_ENV=0 WINEDEBUG=-all
# LIB and LINK hold every input open: libc.lib takes some 490 objects, which with Wine's
# own descriptors pass the soft limit of 1024 open files Docker gives a container on
# Linux (LNK1104 on an object that is there). Raise it to the hard limit.
ulimit -n "$(ulimit -Hn)" 2>/dev/null || true
wineserver -p 2>/dev/null

# The machine this mirror builds for (arch.sh): A the name of its directories (arm\sources, obj\arm), AU that
# of its macros (ARM_SOURCES), MACH the linker's. For ARM64 (ARM64.md) the tools are those of the ARM64
# toolset of the same MSVC (build/get-msvc-arm64.sh): cl, link, lib and the rest by the image's own wrapper
# (wine-msvc, its paths), pointed at bin/Host*/arm64; armasm is armasm64; and a -machine:arm that a script
# still writes out goes to the linker and the librarian as -machine:arm64.
A=arm AU=ARM MACH=arm
if [ "${PIXP_ARCH:-arm}" = arm64 ]; then
    A=arm64 AU=ARM64 MACH=arm64
    A64BIN=/tmp/a64bin
    if [ ! -x $A64BIN/cl ]; then
        mkdir -p $A64BIN
        sed -e 's#bin/Host\$h/arm 2>#bin/Host$h/arm64 2>#' -e 's#lib/arm)#lib/arm64)#' /usr/local/bin/wine-msvc > $A64BIN/wine-msvc
        grep -q "bin/Host\$h/arm64 2>" $A64BIN/wine-msvc || { echo "msvc.sh: the wrapper of the image is not as expected (wine-msvc)" >&2; exit 1; }
        for t in cl dumpbin editbin cvtres nmake undname rc mt; do printf '#!/bin/sh\nexec %s/wine-msvc %s "$@"\n' $A64BIN $t > $A64BIN/$t; done
        printf '#!/bin/sh\nexec %s/wine-msvc armasm64 "$@"\n' $A64BIN > $A64BIN/armasm
        for t in link lib; do
            printf '#!/bin/sh\nfor a; do shift; case $a in [-/][Mm][Aa][Cc][Hh][Ii][Nn][Ee]:[Aa][Rr][Mm]) a=-machine:arm64 ;; esac; set -- "$@" "$a"; done\nexec %s/wine-msvc %s "$@"\n' $A64BIN $t > $A64BIN/$t
        done
        chmod +x $A64BIN/*
    fi
    ls /opt/msvc/VC/Tools/MSVC/*/bin/Host*/arm64/cl.exe > /dev/null 2>&1 || { echo "msvc.sh: no Microsoft C for ARM64 (build/get-msvc-arm64.sh)" >&2; exit 1; }
    export PATH=$A64BIN:$PATH
fi
# For x86 (the x86 side of WOW64, arch.sh): the x86 toolset of the same MSVC (build/get-msvc-x86.sh); the
# directories and macros of the machine are the tree's own, i386 and i386_SOURCES; the assembler is MASM (ml),
# which ntas runs in place of armasm.
if [ "${PIXP_ARCH:-arm}" = x86 ]; then
    A=i386 AU=i386 MACH=x86
    X86BIN=/tmp/x86bin
    if [ ! -x $X86BIN/cl ]; then
        mkdir -p $X86BIN
        sed -e 's#bin/Host\$h/arm 2>#bin/Host$h/x86 2>#' -e 's#lib/arm)#lib/x86)#' /usr/local/bin/wine-msvc > $X86BIN/wine-msvc
        grep -q "bin/Host\$h/x86 2>" $X86BIN/wine-msvc || { echo "msvc.sh: the wrapper of the image is not as expected (wine-msvc)" >&2; exit 1; }
        for t in cl ml dumpbin editbin cvtres nmake undname rc mt; do printf '#!/bin/sh\nexec %s/wine-msvc %s "$@"\n' $X86BIN $t > $X86BIN/$t; done
        for t in link lib; do
            printf '#!/bin/sh\nfor a; do shift; case $a in [-/][Mm][Aa][Cc][Hh][Ii][Nn][Ee]:[Aa][Rr][Mm]) a=-machine:x86 ;; esac; set -- "$@" "$a"; done\nexec %s/wine-msvc %s "$@"\n' $X86BIN $t > $X86BIN/$t
        done
        chmod +x $X86BIN/*
    fi
    ls /opt/msvc/VC/Tools/MSVC/*/bin/Host*/x86/cl.exe > /dev/null 2>&1 || { echo "msvc.sh: no Microsoft C for x86 (build/get-msvc-x86.sh)" >&2; exit 1; }
    export PATH=$X86BIN:$PATH
fi
# A platform whose compiler is clang (TOOLCHAIN=clang in its file of build/platforms: riscv64): the same names for
# its tools, each a link to toolchains/clang/wrap.sh, which says what differs. GAS: its assembler sources are in the
# syntax of GNU's assembler, .s, behind the C preprocessor.
BITS=32 GAS=; [ "${PIXP_ARCH:-arm}" != arm64 ] || BITS=64
if grep -qs '^TOOLCHAIN=clang' /work/RASPI/build/platforms/${PIXP_ARCH:-arm}.conf; then
    # (the commands of its stages name the repository of the host, which is not in the container: under "set -u" that
    # ended every build, 2027-01-02)
    PIXP_REPO=${PIXP_REPO:-/work/RASPI}
    . /work/RASPI/build/platforms/$PIXP_ARCH.conf
    A=$PIXP_ARCH AU=${PIXP_ARCH^^} GAS=1
    [ -x /opt/clang/bin/clang ] || { echo "msvc.sh: no clang for $PIXP_ARCH (build/get-clang-nt.sh)" >&2; exit 1; }
    mkdir -p /tmp/clangbin; for t in cl link lib dumpbin rc cvtres undname; do ln -sf /work/RASPI/build/toolchains/clang/wrap.sh /tmp/clangbin/$t; done
    export PATH=/tmp/clangbin:$PATH PIXP_TRIPLE PIXP_CPUFLAGS
fi
export A AU MACH BITS GAS

K=/work/RASPI/kernel B=/work/RASPI/build

# The sources of the port that are NT's with ARM changes, from their edit scripts
# over the NT tree (tools/ntdiff.pl).
# (a script whose source is missing or is another file than the one it was made over leaves its file out or old:
# that ends the build, where it was a line in a log. PIXP_NTDIFF_MISSING_OK=1 goes on, for a tree that is known
# to lack something.)
# (PIXP_NTDIFF_SKIP=1: a script that takes only the tools from here and has but part of the source trees in its
# container, as the ones of Mesa, FFmpeg, the themes and the resource libraries: the sources were made by the
# stages before it, and with the trees it lacks the step could only fail)
[ "${PIXP_NTDIFF_SKIP:-0}" = 1 ] || perl /work/RASPI/tools/ntdiff.pl apply /work /work/RASPI || [ "${PIXP_NTDIFF_MISSING_OK:-0}" = 1 ] || { echo ">> ntdiff.pl apply failed: a file of the port could not be made from its script (above). Nothing built."; exit 1; }

# NT_UP: as in makefile.def, 1 builds for a uniprocessor and 0 for a multiprocessor;
# every Raspberry Pi has four cores, so the default here is 0.
NT_UP=${NT_UP:-0}
NTUPDEFINE=; [ "$NT_UP" = 0 ] || NTUPDEFINE=-DNT_UP=1

# The machine and build defines of makefile.def (_ARM_ for the RISC machine), and
# the options: no default libraries, wchar_t as NT's unsigned short, no security
# checks, function-level linking, string literals writable and unpooled as the MIPS
# compiler placed them (-GF- after -O2, which pools them read-only), debug
# information in the objects, the C++ of MSVC 2.0: implicit int, no RTTI, no sized
# delete, no thread safe statics, and the warnings of level 1. A free build defines
# DEVL alone, not DBG (sources test #ifdef DBG).
NTDEFINES="-D_ARM_=1 $NTUPDEFINE -DNT_INST=0 -DCONDITION_HANDLING=1 -DWIN32_LEAN_AND_MEAN=1 -DWIN32=100 -D_NT1X_=100 -DWINNT=1 -D_WIN32_WINNT=0x0400 -DDEVL=1 -DFPO=1"
# ntdefines D: those of the SOURCES of component D: with CAIRO_PRODUCT (USER's run-time
# library), the WIN32_DEFINE of makefile.def for Cairo, Unicode unless NOT_UNICODE; no
# WIN32_LEAN_AND_MEAN with NOT_LEAN_AND_MEAN (the shell); and
# the LIBC_DEFINES of makefile.def: NDEBUG (a free build; _DEBUG with DEBUG_CRTS, none with
# USE_MFC30), then _DLL and _MT for the run-time DLL (USE_CRTDLL, USE_MSVCRT20 and
# USE_MSVCRT40 are USE_MSVCRT on a RISC machine), _MT for USE_LIBCMT, nothing more for
# USE_LIBCNTPR, _DLL for USE_NTDLL, USE_SYSDLL and a DRIVER or EXPORT_DRIVER.
ntdefines() {
    local m=$(bash $B/srcmacro.sh $1/sources "*") d=$NTDEFINES t
    if echo "$m" | grep -q "^CAIRO_PRODUCT="; then
        d=$(echo "$d" | sed "s/-DWIN32=100 -D_NT1X_=100/-DWIN32=300 -D_CAIRO_=300/")
        echo "$m" | grep -q "^NOT_UNICODE=" || d="$d -DUNICODE -D_UNICODE"
    fi
    echo "$m" | grep -q "^NOT_LEAN_AND_MEAN=" && d=$(echo "$d" | sed "s/ -DWIN32_LEAN_AND_MEAN=1//")
    if echo "$m" | grep -q "^USE_MFC30="; then :
    elif echo "$m" | grep -q "^DEBUG_CRTS="; then d="$d -D_DEBUG"
    else d="$d -DNDEBUG"
    fi
    # the C++ exceptions and run-time type information of USE_NATIVE_EH (EH_FLAGS /GX /GR of
    # mipsmk.inc), which makefile.def sets for MFC 4 (srcmacro.sh), the MFC_FLAGS of MFC, the
    # USER_C_FLAGS and the flags of the machine, ARM_FLAGS (MIPS_FLAGS of mipsmk.inc): flags of
    # the compiler, which makefile.def does not give RC (ntdefines D rc)
    if [ "${2:-}" != rc ]; then
        echo "$m" | grep -q "^USE_NATIVE_EH=" && d="$d -GX -GR"
        d="$d $(echo "$m" | sed -n "s/^MFC_FLAGS=//p") $(echo "$m" | sed -n "s/^USER_C_FLAGS=//p") $(echo "$m" | sed -n "s/^ARM_FLAGS=//p")"
    fi
    t=$(echo "$m" | sed -n "s/^TARGETTYPE=//p" | tr -d " ")
    if echo "$m" | grep -qE "^USE_(CRTDLL|MSVCRT|MSVCRT20|MSVCRT40)="; then d="$d -D_DLL=1 -D_MT=1"
    elif echo "$m" | grep -q "^USE_LIBCMT="; then d="$d -D_MT=1"
    elif echo "$m" | grep -q "^USE_LIBCNTPR="; then :
    elif echo "$m" | grep -qE "^USE_(NTDLL|SYSDLL)=" || [ "$t" = DRIVER ] || [ "$t" = EXPORT_DRIVER ]; then d="$d -D_DLL=1"
    fi
    echo "$d"
}
CLOPTS="-nologo -c -Zl -Zc:wchar_t- -Zc:forScope- -GS- -Gy -O2 -GF- -Oy- -Z7 -W1 -wd4430 -GR- -Zc:sizedDealloc- -Zc:threadSafeInit- -Zc:tlsGuards-"
# The forced include of every C and C++ compile, as in makefile.def (warning.h: the try,
# except, finally and leave of C); a SOURCES may set its own, also none (make-lib.sh).
COMPILER_WARNINGS=${COMPILER_WARNINGS--FI/tmp/f/pub/warning.h}

# ntsrc SOURCE OUT: the source as NT's build compiles it for ARM: the RISC and
# compiler gates take ARM (riscgate.sed, msvcgate.sed), the includes name the
# farmed headers (incfix.sed), with the ARM port's additions (armport.sed) and the
# C and C++ of Microsoft C 2.0 the compiler of today rejects (msc2.sed); #line keeps the
# original name for the debugger. A quoted include by its path of a header the build
# made in another directory names it there (ntgen, incdirs.sh --gen).
ntgen() {
    grep -q '^[[:space:]]*#[[:space:]]*include[[:space:]]*"\.\.' "$1" || { cat "$1"; return; }
    local d=$(dirname "$1")
    case $d in
    /work/RASPI/ported/*) d=$(bash $B/srcmacro.sh --resolve /work/private "${d#/work/RASPI/ported/}") || { cat "$1"; return; } ;;
    /work/RASPI/apps/*) d=$(bash $B/srcmacro.sh --resolve /work/private "${d#/work/RASPI/apps/}") || { cat "$1"; return; } ;;
    esac
    bash $B/incdirs.sh --gen "$1" "$d"
}
# The data of #pragma data_seg(".CRT$X?") (the run-time: its initializer tables and their bounds,
# cinitexe.c __xc_a ... __xc_z) was in writable sections, as Microsoft C 2.0 put the C++
# initializers (.CRT$XCU); the compiler of today makes those read-only, and the link keeps
# sections of other attributes apart: the bounds then held none and no static constructor ran
# (ole32, rpcss). crtseg (of the source SOURCE) declares each read-only before its pragma, with
# read no macro: io.h of NT defines read as _read, an attribute the compiler ignores (C4109),
# so crt32 fflush.c's _endstdio stayed writable, outside the terminators, and nothing was
# flushed at exit. #line goes on with the line of the pragma.
crtseg() {
    awk -v f="$1" 'match($0, /^[ \t]*#[ \t]*pragma[ \t]+data_seg[ \t]*\([ \t]*"\.CRT\$X[A-Z]*"/) {
        s = substr($0, RSTART, RLENGTH); sub(/^[^"]*"/, "", s); sub(/"$/, "", s)
        printf "#pragma push_macro(\"read\")\n#undef read\n#pragma section(\"%s\", long, read)\n#pragma pop_macro(\"read\")\n#line %d \"%s\"\n", s, NR, f
    } { print }'
}
ntsrc() {
    { echo "#line 1 \"$1\""; ntgen "$1" | tr -d '\032\r' | sed -E -f $B/riscgate.sed -f $B/msvcgate.sed -f $B/incfix.sed | sed -f $B/armport.sed -f $B/msc2.sed | crtseg "$1"; } > "$2" || return 1
    # A source that includes the source of its own name in another directory (crt32\small\
    # timeset.c: "..\time\timeset.c") would include itself by the name incfix.sed leaves: it
    # includes that source (the port's version, if any) as ntsrc makes it, from a directory
    # of its own (OUT.d) that holds the headers of the directory of that source, which its
    # quoted includes find first, as they found them beside it.
    local b=$(basename "$1") l d p r f
    grep -qiF "$b\"" "$1" || return 0
    l=$(echo "$b" | tr A-Z a-z)
    d=$(dirname "$1")
    case $d in
    /work/RASPI/ported/*) d=$(bash $B/srcmacro.sh --resolve /work/private "${d#/work/RASPI/ported/}") || return 0 ;;
    /work/RASPI/apps/*) d=$(bash $B/srcmacro.sh --resolve /work/private "${d#/work/RASPI/apps/}") || return 0 ;;
    esac
    p=$(tr -d '\032\r' < "$1" | sed -nE "s/^[[:space:]]*#[[:space:]]*include[[:space:]]*\"([^\"]*[\\\\/]$(echo "$b" | sed 's/[.[\*^$]/\\&/g'))\".*/\1/Ip" | head -1)
    [ -n "$p" ] && r=$(bash $B/srcmacro.sh --resolve "$d" "$p") && [ "$r" != "$d/$b" ] || return 0
    rm -rf "$2.d"; mkdir -p "$2.d"
    for f in $(dirname "$r")/*.[Hh] $(dirname "$r")/*.[Hh][Xx][Xx] $(bash $B/portdir.sh $(dirname "$r"))/*.[Hh]; do
        [ -f "$f" ] && ntsrc "$f" "$2.d/$(basename "$f" | tr A-Z a-z)"
    done
    f=$(bash $B/portdir.sh $(dirname "$r"))/$(basename "$r" | tr A-Z a-z)
    [ -f "$f" ] || f=$r
    ntsrc "$f" "$2.d/$l" && sed -i -E "s|^([[:space:]]*#[[:space:]]*include[[:space:]]*)\"$l\"|\1\"$(basename "$2").d/$l\"|" "$2"
}

# ntcc OBJ SOURCE OPTION...: compile a C or C++ source; its messages to OBJ.err, and
# those of a function that falls off its end (C4715: what the return register held was
# its value under Microsoft C 2.0, not under the compiler of today) to obj/c4715.log.
# Without -D_MT, for the single-threaded run-time (inc/stcrt.h). -GX is the C++ exceptions
# of Visual C++ 4.2, which catch (...) catches system exceptions in: -EHa today (-GX is
# -EHsc).
ntcc() {
    local o=$1 s=$2 st=-FI$K/inc/stcrt.h a=() x; shift 2
    case " $* " in *" -D_MT "*|*" -D_MT="*|*" /D_MT "*|*" /D_MT="*) st= ;; esac   # (/D_MT: dxvoice's sources.inc writes it so)
    for x in "$@"; do case $x in -GX|/GX) a+=(-EHa) ;; *) a+=("$x") ;; esac; done
    local b=(); for x in "${a[@]}"; do [ "$x" = -EHa ] || b+=("$x"); done
    if ! cl $CLOPTS $st $COMPILER_WARNINGS "${a[@]}" -Fo$o "$s" > $o.err 2>&1; then
        # (a function with __try beside objects that have destructors: allowed by XP's /GX where nothing
        # between them can throw a C++ exception, refused with -EHa, under which anything can (C2712: lbact.cpp
        # of com\complus\colbact, agent.cpp of the COM+ event system). Such a source is compiled as XP
        # compiled it, -EHsc: its catch (...) then does not see a system exception)
        if grep -q "error C2712" $o.err && case " $CLOPTS ${a[*]} " in *" -EHa "*) true ;; *) false ;; esac &&
           cl ${CLOPTS//-EHa/-EHsc} $st $COMPILER_WARNINGS "${a[@]/#-EHa/-EHsc}" -Fo$o "$s" > $o.err 2>&1; then
            echo "   $(basename $s): -EHsc (__try beside objects with destructors)"
        # (and where the compiler of today refuses that as well, which the compilers of XP did not: without
        # unwinding, as every such source was compiled until 2026-11-25; its destructors do not run when
        # an exception passes)
        elif grep -q "error C2712" $o.err && cl ${CLOPTS//-EHa/} $st $COMPILER_WARNINGS "${b[@]}" -Fo$o "$s" > $o.err 2>&1; then
            echo "   $(basename $s): no unwinding (__try beside objects with destructors, C2712)"
        else echo "   CC FAIL $(basename $s): $(grep -m${CC_ERRS:-1} -E "error|fatal" $o.err)"; return 1; fi
    fi
    grep -h C4715 $o.err >> /work/RASPI/obj/c4715.log || true
}
# ntcxx DIR: -TP for a component whose SOURCES compile its C sources as C++ (USECXX_FLAG=/Tp,
# which makefile.def's rules put before each .c source)
ntcxx() { [ -z "$(bash $B/srcmacro.sh $1/sources USECXX_FLAG | tr -d ' ')" ] || echo -TP; }

# ntas OBJ SOURCE OPTION...: assemble an armasm source (Thumb-2), after the C
# preprocessor for its includes and defines (as NT's .s sources were), with the
# ARM assembler macros of the Windows SDK (kxarm.h: entries, prologs and their
# unwind data) after the include directories given.
KXARM=$(ls -d /opt/msvc/kits/Include/*/shared | tail -1)
ntas() {
    local o=$1 s=$2; shift 2
    # (x86: a MASM source, which ml preprocesses itself; of the options the defines and include directories)
    if [ "$A" = i386 ]; then
        local a=() x
        for x; do case $x in -D*|-I*) a+=("$x") ;; esac; done
        # (a segment register stored or loaded through "dword ptr", which the assembler XP was built with took and wrote as
        # the 16 bits it is, raise.asm of rtl: the assembler of today wants the size said right, "word ptr". The
        # source is assembled from a copy with that changed.)
        # (and XMMWORD, which ceil_pentium4.asm of the C run-time defines for itself as OWORD, is a word of the
        # assembler by now: that line is left out)
        # (the sources it includes are of the same kind, emf386.asm of ntdll under emulator.asm: every .asm and
        # .inc of the directory is copied so, into a directory that is first among the includes)
        local d=$o.x86d f; mkdir -p $d
        for f in "$(dirname "$s")"/*.asm "$(dirname "$s")"/*.inc; do [ -f "$f" ] && sed -E "s/^([[:space:]]*mov[[:space:]]+)dword([[:space:]]+ptr[[:space:]]*\\[[^]]*\\][[:space:]]*,[[:space:]]*[c-gs]s[[:space:]]*(;.*)?)\$/\\1word\\2/I; s/^([[:space:]]*mov[[:space:]]+[c-gs]s[[:space:]]*,[[:space:]]*)dword([[:space:]]+ptr)/\\1word\\2/I; /^[[:space:]]*XMMWORD[[:space:]]+TEXTEQU/Id" "$f" > $d/$(basename "$f"); done
        ml -nologo -c -coff -Cx -Zm "${a[@]}" -I$d -I$(dirname "$s") -Fo$o $d/$(basename "$s") > $o.err 2>&1 || { echo "   AS FAIL $(basename $s): $(grep -m1 -E "error" $o.err)"; return 1; }
        return 0
    fi
    if [ -n "$GAS" ]; then
        local a=() x; for x; do case $x in -D*|-I*) a+=("$x") ;; esac; done
        # (kernel/inc last: the assembler macros of the port, kxriscv64.h, for user mode too)
        LD_PRELOAD=/opt/clang/winpath.so /opt/clang/bin/clang --target=$PIXP_TRIPLE $PIXP_CPUFLAGS -x assembler-with-cpp -c "${a[@]}" -idirafter /work/RASPI/kernel/inc -o $o "$s" > $o.err 2>&1 || { echo "   AS FAIL $(basename $s): $(grep -m1 -E "error" $o.err)"; return 1; }
        return 0
    fi
    cl -nologo -EP "$@" -I$KXARM "$s" > $o.asm 2> $o.err || { echo "   CPP FAIL $(basename $s): $(grep -m1 -E "error|fatal" $o.err)"; return 1; }
    armasm -nologo -g $o.asm $o > $o.err 2>&1 || { echo "   AS FAIL $(basename $s): $(grep -m1 -E "error" $o.err)"; return 1; }
}

# par COMMAND...: the compile of one source in the background, at most CJ (default 4) at
# once; pwait waits for them all and sets PAROK and PARFAIL to the numbers that succeeded
# and failed.
CJ=${CJ:-4}
PARD=$(mktemp -d)
par() {
    while [ $(jobs -rp | wc -l) -ge $CJ ]; do wait -n || true; done
    { "$@" && touch $PARD/ok.$BASHPID || touch $PARD/fail.$BASHPID; } &
}
pwait() {
    wait
    PAROK=$(ls $PARD | grep -c "^ok" || true)
    PARFAIL=$(ls $PARD | grep -c "^fail" || true)
    rm -f $PARD/*
}

# ntlib LIB OBJ...: a library. Of the definitions of a symbol in more than one
# object the 1994 LIB indexed the first, that of today indexes the last: it gets
# the objects in reverse order.
ntlib() {
    local l=$1 o= f; shift
    # (never the library itself among what it is made of: a rule of NTTARGETFILES that copies xml.lib of shell\lib names it as its own input,
    # and the library removed just below was then an input that is not there, LNK1104, on 2026-11-26)
    for f in "$@"; do [ "${f,,}" = "${l,,}" ] || o="$f $o"; done
    # (and a library made of itself alone is there already: a rule that copies it elsewhere)
    [ -n "$o" ] || { [ $# -gt 0 ] && [ -f $l ]; return; }
    rm -f $l; lib -nologo -out:$l $o > $l.err 2>&1 || { echo "   LIB FAIL $(basename $l): $(grep -m1 -E "error|fatal" $l.err)"; return 1; }
}

# ntimplib DEF LIB OUT: install the import library LIB of DEF as OUT (DEF beside it)
# when DEF changed: makefile.def made an import library again only from a changed
# .def, so relinking an image does not relink the images that import from it. OUT
# is installed again when something else wrote it after DEF.
ntimplib() {
    [ -f $3 ] && [ ! $3 -nt ${3%.lib}.def ] && cmp -s $1 ${3%.lib}.def || { cp $2 $3 && cp $1 ${3%.lib}.def; }
}

# The versions makefile.def gives every image: LINKVER (LINK_OS_VERSIONS) to the link,
# and NT 4.00 as the subsystem version (SUBSYSTEM_NATVER, _WINVER, _CONVER), or the
# SUBSYSTEM_VERSION of the SOURCES. The linker for ARM writes subsystem version 6.02
# whatever it is given (LNK4010): ntver IMAGE [VERSION] sets it in the linked image
# (tools/pe2img). The kernel reports its own as the version of NT (init.c), and
# CreateProcess runs no image of a later one. It also gives the image the misc debug
# record binplace left in every image of NT, the name IMAGEHLP gives its module.
LINKVER="-version:4.00 -osversion:4.00"
ntver() {
    # (again when the tool did not end well: the emulator it runs on stops now and then on an assertion of its
    # own, "thumb_tr_translate_insn", 12 of 169 builds on 2026-11-26, and the image was then left as the linker
    # wrote it, without what the tool sets. Said aloud when no try ends well)
    local i
    for i in 1 2 3 4 5; do bash /work/RASPI/tools/host.sh pe2img -version ${2:-4.00} -misc $1 && return 0; done
    echo "   VERSION STAMP FAILED: $1 (pe2img)" >&2; return 1
}

# ntlinkflags D: the options of the LINKER_FLAGS of the SOURCES of component D that make its
# image: the sections it merges or sets (a keyboard layout all in its .data, which win32k.sys
# reads from the file; a shared section) and the symbols it includes. Those of the map, the
# listings and the warnings of the 1996 linker are left out (the map is always made).
ntlinkflags() {
    bash $B/srcmacro.sh $1/sources LINKER_FLAGS | tr " " "\n" | grep -iE "^[-/](merge|section|include):" | tr "\n" " "
}

# ntpch D OUT: the -I of directory OUT, holding the PRECOMPILED_INCLUDE of the SOURCES of
# component D as ntsrc makes it. Its sources include it by name (<pch.cxx> of ntdll), which
# the NT build answered from the precompiled header (/Yu) without looking for the file.
# A header another component made (PRECOMPILED_TARGET in its obj: com2int.pch of OLE's
# com\inc, which the com libraries share) holds what that one found: its include path too.
ntpch() {
    local p=$(bash $B/srcmacro.sh $1/sources PRECOMPILED_INCLUDE | tr -d " " | tr "\\\\" /) f t m
    [ -n "$p" ] && f=$(bash $B/srcmacro.sh --resolve $1 "$p") || return 0
    mkdir -p $2 && ntsrc $f $2/$(basename "$f" | tr A-Z a-z) && echo "-I$2"
    t=$(bash $B/srcmacro.sh $1/sources PRECOMPILED_TARGET | tr -d " " | tr "\\\\" /)
    case $t in */obj/*) t=$(bash $B/srcmacro.sh --resolve $1 "${t%%/obj/*}") || return 0 ;; *) return 0 ;; esac
    [ "$(realpath $t)" != "$(realpath $1)" ] || return 0
    m="bash $B/srcmacro.sh $t/sources"
    bash $B/incdirs.sh $t "$($m MFC_INCLUDES);$($m USER_INCLUDES);$($m INCLUDES)"
}

# ntpchobj D OUT: in directory OUT, the source of the object of the PRECOMPILED_INCLUDE of
# component D (HEADEROBJNAME: PRECOMPILED_OBJ, else named as the include; with a
# PRECOMPILED_OPTION, a PRECOMPILED_OBJ alone), which makefile.def compiles from its
# pch_hdr.src (#include "<include>"), C or C++ (an include .hxx, .cxx or .cpp,
# PRECOMPILED_CXX), and links with the objects or puts in the library. A source of the
# SOURCES of that name (pch.cxx of ntdll) is that object: the NT build made it once.
ntpchobj() {
    local m="bash $B/srcmacro.sh $1/sources" p o x=c
    p=$($m PRECOMPILED_INCLUDE | tr -d " " | tr "\\\\" /); [ -n "$p" ] || return 0
    o=$($m PRECOMPILED_OBJ | tr -d " " | tr "\\\\" /)
    [ -n "$o" ] || [ -z "$($m PRECOMPILED_OPTION)" ] || return 0
    o=$(basename "${o:-$p}" | tr A-Z a-z); o=${o%.*}
    $m SOURCES | tr " " "\n" | sed "s#.*[\\\\/]##" | tr A-Z a-z | grep -qE "^$o\.(c|cxx|cpp)$" && return 0
    case $p in *.[Hh][Xx][Xx]|*.[Cc][Xx][Xx]|*.[Cc][Pp][Pp]) x=cxx ;; esac
    [ -z "$($m PRECOMPILED_CXX | tr -d " ")" ] || x=cxx
    # (an include that is a source of that name, ..\astghead.cxx of OLE's async docfile: that
    # source, which the source made here would include in its place)
    [ "$(basename "$p" | tr A-Z a-z)" != "$o.$x" ] || { bash $B/srcmacro.sh --resolve $1 "$p"; return; }
    mkdir -p $2 && printf '#include "%s"\n' "$(basename "$p" | tr A-Z a-z)" > $2/$o.$x && echo $2/$o.$x
}

# ntyu D EXT SRC: a source of component D (c, cxx or cpp) as ntsrc made it, when makefile.def
# compiled it with the precompiled header (/Yu: the C sources, the C++ ones with PRECOMPILED_CXX
# or an include .hxx, .cxx or .cpp; the /Yu of a PRECOMPILED_OPTION): the compiler took all it
# had before the include of that header from the header, and read none of the text there
# (shell32's grepstrs.c declares functions there by types the header defines). Those lines
# are left blank. With a /Yu of no header and a PRECOMPILED_SOURCEFILE instead of a header,
# the precompiled state is that of the source file (/Yc), which a source takes in place of
# all its text up to its #pragma hdrstop: the type library of OLE Automation (tlibpch.cxx,
# #pragma hdrstop(RTPCHNAME)); the source file itself is compiled as it is.
ntyu() {
    local m="bash $B/srcmacro.sh $1/sources" p x=c o s
    o=$($m PRECOMPILED_OPTION)
    if [ -n "$(echo $o)" ]; then
        p=$(echo "$o" | sed -nE 's#.*[-/][Yy]u([^ ]+).*#\1#p')
        # (a /Yu of no header: to the #pragma hdrstop, which follows the include of the
        # PRECOMPILED_INCLUDE: wstart.cpp of netsetup includes registry.hxx before it)
        [ -n "$p" ] || p=$($m PRECOMPILED_INCLUDE | tr -d " ")
        s=$($m PRECOMPILED_SOURCEFILE | tr -d " ")
        if [ -z "$p" ] && [ -n "$s" ]; then
            s=$(basename "$(echo "$s" | tr "\\\\" /)" | tr A-Z a-z)
            case $s in *.[Cc][Xx][Xx]|*.[Cc][Pp][Pp]) x=cxx ;; esac
            case $2 in c) [ $x = c ] ;; *) [ $x = cxx ] ;; esac || return 0
            [ "$(basename "$3")" != "${s%.*}.$2" ] || return 0
            awk -v h="$s" '
            NR > 1 && !f && /^[ \t]*#[ \t]*pragma[ \t]+hdrstop/ { f = NR }
            { l[NR] = $0 }
            END { for (i = 1; i <= NR; i++) print (i == f) ? "#include \"" h "\"" : (f && i > 1 && i < f) ? "" : l[i] }' "$3" > "$3.yu" && mv "$3.yu" "$3"
            return 0
        fi
    else
        p=$($m PRECOMPILED_INCLUDE | tr -d " ")
        case $p in *.[Hh][Xx][Xx]|*.[Cc][Xx][Xx]|*.[Cc][Pp][Pp]) x=cxx ;; esac
    fi
    [ -n "$p" ] || return 0
    [ -z "$($m PRECOMPILED_CXX | tr -d " ")" ] || x=cxx
    case $2 in c) [ $x = c ] ;; *) [ $x = cxx ] ;; esac || return 0
    p=$(basename "$(echo "$p" | tr "\\\\" /)" | tr A-Z a-z)
    awk -v h="$p" '
    NR > 1 && !f && match($0, /^[ \t]*#[ \t]*include[ \t]*["<][^">]*[">]/) {
        s = substr($0, RSTART, RLENGTH); sub(/^[^"<]*["<]/, "", s); sub(/[">]$/, "", s); sub(/^.*[\\\/]/, "", s)
        if (tolower(s) == h) f = NR
    }
    { l[NR] = $0 }
    END { for (i = 1; i <= NR; i++) print (f && i > 1 && i < f) ? "" : l[i] }' "$3" > "$3.yu" && mv "$3.yu" "$3"
}
