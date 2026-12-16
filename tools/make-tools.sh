#!/usr/bin/env bash
# Build NT's build tools into obj/host; they run on the 32-bit ARM Wine of the build
# image (tools/host.sh). The tools that make NT's headers (HEXTRACT, HSPLIT, WCSHDR,
# WS2HDR, ZWAPI, LISTMUNG, MC, and MKMSG of the message files of vctools: nmake's),
# KBDTOOL, pe2img, midlcpp and msvcexe (CL.EXE and LINK.EXE, which
# GUIDLIB runs) come first, with the C run-time and
# headers of the SDK of Microsoft C, as NT took them from the SDK of the machine it
# was built on. Then the header pass (build/mkgen.sh), ksarm.h, NT's C run-time (each
# made when missing) and the import libraries of kernel32, user32 and advapi32; then RC, RCPP, MIDL with its parser tools, SOLIDPP, UIXPORT, MAPMSG and GUIDLIB,
# NT console programs of NT's headers and static C run-time (RC is its front end and RCDLL
# in one program), and the import library of ntdll the registry tools take. MIBCC links
# snmp.lib, the import library of snmpapi.dll, which the build makes: it is made alone, after it.
#
# The host tools are a step of their own, before any build of the system: "host" makes them and
# nothing else (the tools of the headers, those of XP among them, and what they need of the host:
# a module of Perl the Perl of the build image lacks). The build scripts make no tool themselves.
#
# Usage:  tools/make-tools.sh host       # the host tools alone (obj/host): run first, and again when one is added
#         tools/make-tools.sh            # those, then the header pass, the C run-time and the rest of the tools but MIBCC
#         tools/make-tools.sh mibcc      # those and MIBCC alone
#         tools/make-tools.sh wow64      # the host tools, then SORTPP and GENTHNK of WOW64 alone
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ../build/arch.sh
NT40="$(cd ../.. && pwd)"
B=$NT40/RASPI/build

# (a module of Perl a script of the XP tree uses, tools\shfusion2.bat, which makes the isolation aware
# stubs of the headers of the shell, and the Perl of the build image does not have: that of the host)
PM=$NT40/RASPI/obj/host/perl/Class/Struct.pm
[ -f "$PM" ] || { mkdir -p "$(dirname "$PM")" && cp "$(perl -MClass::Struct -e 'print $INC{q(Class/Struct.pm)}')" "$PM"; }

docker run --rm -v "$NT40/../nt35/msvc":/opt/msvc -v "$NT40/../nt35":/nt35:ro -v "$NT40/../XPSP1":/XPSP1:ro -v "$NT40/../XPSP1":/work/nt:ro -v "$NT40/../w2k":/work/w2k:ro -v "$NT40/../ws03":/work/ws03:ro -v "$NT40":/work -v "$NT40/../nt40/private":/work/private:ro -v "$NT40/../nt40/public":/work/public:ro -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -eu
H=/work/RASPI/obj/host
T=/tmp/tools
S=/work/private/sdktools
mkdir -p $H
export WINEDEBUG=-all
wineserver -p
# the versions of NT sources the port changes, made from their edit scripts (tools/ntdiff.pl)
perl /work/RASPI/tools/ntdiff.pl apply /work /work/RASPI
# tool NAME DIR [OPTION...]: the C sources of the SOURCES of DIR (else NAME.C) and its
# resource script, ^Z and CR stripped, and the versions of the port (portdir.sh); a tool
# newer than these is not made again (a tool removed from obj/host is made again)
tool() {
    local n=$1 d=$2 s f r=; shift 2
    f=$H/$(echo $n | tr a-z A-Z).EXE
    [ -f $f ] && [ -z "$(find $d $(bash portdir.sh $d) -type f -newer $f -print -quit 2>/dev/null)" ] && return 0
    mkdir -p $T/$n
    for f in $d/*.[CcHh] $d/*.[Rr][Cc] $(bash portdir.sh $d)/*.[CcHh]; do [ ! -f $f ] || tr -d "\032\r" < $f > $T/$n/$(basename $f | tr A-Z a-z); done
    s=$(bash srcmacro.sh $d/sources SOURCES 2>/dev/null | tr A-Z a-z | tr " " "\n" | grep "\.c$") || s=$n.c
    if [ -f $T/$n/$n.rc ]; then
        (cd $T/$n && rc -nologo -I/work/public/sdk/inc -fo $n.res $n.rc > rc.err 2>&1) || { tr -d "\r" < $T/$n/rc.err; exit 1; }
        r=$n.res
    fi
    (cd $T/$n && cl -nologo -O2 -GF- -MT -w -I. -D_ARM_ -D_CRTAPI1=__cdecl -D_CRT_NON_CONFORMING_SWPRINTFS "$@" $s $r \
        -Fe$H/$(echo $n | tr a-z A-Z).EXE user32.lib > cl.err 2>&1) || { tr -d "\r" < $T/$n/cl.err | grep -m5 -E "error|fatal"; exit 1; }
    echo "   obj/host/$(echo $n | tr a-z A-Z).EXE"
}
# (HEXTRACT of XP: the header pass of XP takes its -f2, which keeps ULONGLONG and ULONG_PTR, and
# -xt; its -f is that of NT 4.0. It names its copyright from the version headers of XP)
mkdir -p /tmp/src/xpver && cp -p /work/nt/public/sdk/inc/common.ver /work/nt/public/sdk/inc/ntverp.h /work/nt/public/sdk/inc/ieverp.h /tmp/src/xpver/
tool hextract /work/nt/sdktools/hextract -I/tmp/src/xpver
tool hsplit $S/hsplit
tool wcshdr $S/wcshdr -D_OS2_20_=0 -Dnear= -Dfar= -Dpascal=
tool ws2hdr $S/ws2hdr
tool zwapi $S/zwapi
tool listmung $S/listmung
tool mc $S/vctools/mc
tool mkmsg $S/vctools/msg
# (the keyboard layouts, ntuser\kbd: the sources of each from its kbd*.txt)
tool kbdtool $S/kbdtool
# (XP: XPKBDTOOL, kbdtool of XP, whose -k makes the fallback layout win32k.sys embeds, kbdus.c of
# ntuser\kernel; that of NT 4.0 makes the layouts of NT 4.0)
[ -d /work/RASPI/obj/xp/gen ] && tool xpkbdtool /work/nt/sdktools/kbdtool -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -I$(bash xptree.sh)/public/sdk/inc -I/work/nt/public/internal/windows/inc
# (XP: XPLISTMUNG, listmung of XP, which leaves out the BeginTranslate and EndTranslate tags of the
# list of the simple calls of win32k, ntuser\inc\scf.lst; that of NT 4.0 has none)
[ -d /work/RASPI/obj/xp/gen ] && tool xplistmung /work/nt/sdktools/listmung
# (XP: XPHSPLIT, hsplit of XP, for the .w files of its shell: their ;begin_internal blocks and its -e;
# the recipes of the components run it, build/xpnmk.sh)
[ -d /work/RASPI/obj/xp/gen ] && tool xphsplit /work/nt/sdktools/hsplit -DLATEST_WIN32_WINNT_VERSION=0x0501
# (XP: XPPRODFILT, prodfilt of XP, which filters the setup INFs by product and platform, with the
# letter the port gives ARM, r, among the 32-bit platforms (build/make-xptxtsetup.sh))
[ -d /work/RASPI/obj/xp/gen ] && tool xpprodfilt /work/nt/base/ntsetup/inf/win4/tools/prodfilt -DUNICODE -D_UNICODE
# (the alias objects of oldnames.lib of the C run-time, crt/make-crt.sh OLDNAMES)
tool aliasobj $S/vctools/crt/libw32/tools/source
# (XP: MUNGE of the header pass of ntos\makefil0, wdm.h from wdm.mng: a program of the headers
# of NT, those of XP the header pass made (obj/xp/gen, in the view of xptree.sh), with the routines
# of ztools it calls, forfile and those it takes (with the defines of ztools), and the Rtl routines
# of ntdll; try and except are the keywords of the excpt.h of XP, which the C run-time of Microsoft C lacks)
if [ -d /work/RASPI/obj/xp/gen ]; then
    Z=/work/nt/sdktools/ztools XV=$(bash xptree.sh)
    mkdir -p /tmp/src/munge
    cp -p /work/nt/sdktools/munge/munge.[ch] /work/nt/sdktools/munge/munge.rc $Z/src/forfile.c $Z/src/find.c $Z/src/update.c \
          $Z/src/string.c $Z/src/pathchr.c $Z/src/pname.c $Z/src/zalloc.c $Z/src/cvtoem.c /tmp/src/munge/
    tool munge /tmp/src/munge -I$XV/public/sdk/inc -I$Z/inc -D_OS2_20_=0 -Dnear= -Dfar= -Dpascal= -Dregister= -DNPSZ=LPSTR \
        -Dtry=__try -Dexcept=__except -Dfinally=__finally -Dleave=__leave \
        forfile.c find.c update.c string.c pathchr.c pname.c zalloc.c cvtoem.c ntdll.lib
fi
# (XP: GENLVL of the header pass, the debug print filter of base\published\componentid.tab)
tool genlvl /work/nt/sdktools/genlvl
# (XP: M4, the macro processor of sdktools, which the recipes of components run: mix.cpp and modeflag.h
# of DirectSound, the headers of DirectInput, multimedia\published\directx\dinput)
tool m4 /work/nt/sdktools/m4
# (XP: GENERR, error.h of rtl from the table of generr.c, make-xplib.sh pass 0)
tool generr /work/nt/sdktools/generr
# (XP: GENSRV, the system service stubs of ke, make-xplib.sh pass 0; that of NT 4.0, below, no more)
tool gensrv /work/nt/sdktools/gensrv
mkdir -p /tmp/src && cp -p /work/RASPI/tools/pe2img.c /work/RASPI/tools/midl/midlcpp.c /work/RASPI/tools/msvcexe.c /tmp/src/
tool pe2img /tmp/src
tool midlcpp /tmp/src
tool msvcexe /tmp/src
for t in CL LINK; do cmp -s $H/MSVCEXE.EXE $H/$t.EXE || cp $H/MSVCEXE.EXE $H/$t.EXE; done
bash mkfarm.sh /tmp/f > /dev/null
'
case "${1:-}" in host|headers) exit 0 ;; esac

if [ "${1:-}" != mibcc ] && [ "${1:-}" != wow64 ]; then
"$B/make-ksarm.sh"
for c in ST:libc MT:libcmt; do
    [ -f ../obj/um/${c#*:}.lib ] || (cd ../crt && ./make-crt32.sh ${c%:*})
done
# (the export list of user32 is made with the lists of ntuser\inc, a component of pass 0)
[ -f ../obj/gen/tree/ntos/w32/ntuser/inc/daytona/cb.lst ] || "$B/make-lib.sh" w32/ntuser/inc/daytona
for c in windows/base/client/daytona:kernel32 ntos/w32/ntuser/client/daytona:user32 windows/base/advapi/daytona:advapi32; do
    [ -f ../obj/um/${c#*:}.lib ] || IMPLIB=1 ROOT=/work/private "$B/make-dll.sh" ${c%:*}
done
fi

docker run --rm -e CJ="${CJ:-4}" -e ONLY="${1:-}" -v "$NT40/../nt35/msvc":/opt/msvc -v "$NT40/../nt35":/nt35:ro -v "$NT40/../XPSP1":/XPSP1:ro -v "$NT40/../XPSP1":/work/nt:ro -v "$NT40/../w2k":/work/w2k:ro -v "$NT40/../ws03":/work/ws03:ro -v "$NT40":/work -v "$NT40/../nt40/private":/work/private:ro -v "$NT40/../nt40/public":/work/public:ro -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -eu
. ./msvc.sh
H=/work/RASPI/obj/host
U=/work/RASPI/obj/um
T=/tmp/tools
S=/work/private/sdktools
M=/work/private/rpc
SUBSYS="ke rtl" bash mkfarm.sh /tmp/f
BASE=$(tr -d "\r" < /work/public/sdk/lib/coffbase.txt | awk "tolower(\$1) == \"usermode\" {print \$2; exit}")
host() { bash /work/RASPI/tools/host.sh "$@"; }
macro() { bash srcmacro.sh $1/sources $2 | sed "s/\$([A-Za-z_0-9]*)//g"; }
# srcs DIR [EXT]: the sources of the SOURCES of DIR (C, or the extensions EXT)
srcs() { macro $1 SOURCES | tr " " "\n" | grep -iE "\.(${2:-c})$" | while read -r f; do ls -d $1/* | grep -ix "$1/$f"; done; }
# ntc OUT DIR [OPTION...] -- SOURCE...: compile as NT compiles a program of component DIR,
# the sources by the pool of msvc.sh (par, pwait); a failed one stops the build when all are done
ntc() {
    local o=$1 d=$2 a=() f; shift 2
    while [ "$1" != -- ]; do a+=("$1"); shift; done; shift
    mkdir -p $o
    a+=(-I$K/inc -I/tmp/f/ovr $(bash incdirs.sh $d "$(macro $d INCLUDES)") -I/tmp/f/oak -I/tmp/f/pub -I/tmp/f/crt $(bash relinc.sh "$@") -I$d)
    for f; do par ntc1 $f; done
    pwait; [ $PARFAIL -eq 0 ] || exit 1
}
# one source of ntc (its o and a), the version of the port when there is one (portdir.sh)
ntc1() {
    local f=$1 b=$(basename "${1%.*}" | tr A-Z a-z) p
    p=$(bash portdir.sh $(dirname $f))/$(basename $f | tr A-Z a-z)
    [ -f $p ] && f=$p
    case $f in
    *.[Cc][Xx][Xx]) ntsrc $f $o/$b.cxx && ntcc $o/$b.obj $o/$b.cxx $NTDEFINES "${a[@]}" ;;
    *) ntsrc $f $o/$b.c && ntcc $o/$b.obj $o/$b.c $NTDEFINES "${a[@]}" ;;
    esac
}
# prog NAME CRT OBJECT...: link the console program obj/host/NAME.EXE with NT C run-time CRT
# (FORCE: the force option of the link, -force:multiple unless set)
prog() {
    local n=$(echo $1 | tr a-z A-Z) c=$2; shift 2
    link -nologo -machine:arm -release ${FORCE:--force:multiple} -subsystem:console -entry:mainCRTStartup -base:$BASE -nodefaultlib \
         -out:$H/$n.EXE "$@" $U/$c.lib $U/advapi32.lib $U/kernel32.lib $U/user32.lib > $T/link.err 2>&1 \
      || { grep -E "error|unresolved" $T/link.err | head -20; exit 1; }
    echo "   obj/host/$n.EXE"
}
mkdir -p $T
if [ "$ONLY" != mibcc ] && [ "$ONLY" != wow64 ]; then
# (GENSRV is that of XP, above)

# (GENERR is that of XP, above: error.h of rtl is made by the pass 0 of make-xplib.sh)

# RC: RCDLL, the compiler, with its front end, and the message table of RCDLL
# (rcmsgs.mc, by mc in mcinc.sh as rcdll\makefile.inc makes it). RC compiles its own
# resources.
V=$S/vctools
ntc $T/rc $V/rcdll $(macro $V/rcdll C_DEFINES) -- $(srcs $V/rcdll)
ntsrc $V/rc/rc.c $T/rc/rcmain.c && ntcc $T/rc/rcmain.obj $T/rc/rcmain.c $NTDEFINES -D_MT -I/tmp/f/dirs$V/rcdll -I/tmp/f/oak -I/tmp/f/pub -I/tmp/f/crt
prog rc libcmt $T/rc/*.obj
cp /tmp/f/mc/sdktools/vctools/rcdll/* $T/rc/ && tr -d "\032\r" < $V/rcdll/rcdll.rc > $T/rc/rcdll.rc
(cd $T/rc && host rc -r -fo rc.res -I. -I/tmp/f/pub -I/tmp/f/crt rcdll.rc > rc.err 2>&1) || { cat $T/rc/rc.err; exit 1; }
prog rc libcmt $T/rc/*.obj $T/rc/rc.res

# RCPP, the preprocessor of the hive build (public\oak\bin\mkhives.cmd)
ntc $T/rcpp $S/rcpp $(macro $S/rcpp C_DEFINES) -- $(srcs $S/rcpp)
tr -d "\032\r" < $S/rcpp/rcpp.rc > $T/rcpp/rcpp.rc
(cd $T/rcpp && host rc -r -fo rcpp.res -I. -I/tmp/f/pub -I/tmp/f/crt rcpp.rc > rc.err 2>&1) || { cat $T/rcpp/rc.err; exit 1; }
prog rcpp libc $T/rcpp/*.obj $T/rcpp/rcpp.res

# SOLIDPP, the id preprocessor of the Solitaire build (windows\shell\games\sol\makefile.inc)
D=/work/private/windows/shell/games/sol
ntc $T/solidpp $D -- $D/solidpp.c
prog solidpp libc $T/solidpp/solidpp.obj

# UIXPORT, the export lists of the NET UI DLLs from the symbols of their libraries
# (net\ui\common\src\dll3\makefile.inc)
ntc $T/uixport $S/uixport -- $S/uixport/uixport.c
prog uixport libc $T/uixport/uixport.obj

# MAPMSG, the message files of the message definitions of headers (net\messages\makefile.inc)
ntc $T/mapmsg $S/mapmsg -- $S/mapmsg/mapmsg.c
prog mapmsg libc $T/mapmsg/mapmsg.obj

# GUIDLIB, a library of an object for each GUID of a file (types\uuid\makefile.inc: uuid.lib),
# with its message table (messages.mc, by mc in mcinc.sh as its makefile.inc makes it)
ntc $T/guidlib $S/guidlib -- $(srcs $S/guidlib)
cp /tmp/f/mc/sdktools/guidlib/* $T/guidlib/ && tr -d "\032\r" < $S/guidlib/guidlib.rc > $T/guidlib/guidlib.rc
(cd $T/guidlib && host rc -r -fo guidlib.res -I. -I/tmp/f/pub -I/tmp/f/crt guidlib.rc > rc.err 2>&1) || { cat $T/guidlib/rc.err; exit 1; }
prog guidlib libc $T/guidlib/*.obj $T/guidlib/guidlib.res

# MIDL (rpc\midl20), the RPC interface compiler, and the parser tools of rpc\midlnew
# (midlyacc, midlpg, midleb) midl20\makefil0 makes its IDL and ACF grammars with.
# The parser tools fail by exit(): completing is success.
for t in yacc:midlyacc pg:midlpg erec:midleb; do
    d=$M/midlnew/${t%%:*}
    ntc $T/${t#*:} $d $(macro $d C_DEFINES) -- $(srcs $d)
    prog ${t#*:} libc $T/${t#*:}/*.obj
done
G=$T/midl
mkdir -p $G/front $G/include
for f in $M/midl20/front/*; do tr -d "\032\r" < $f > $G/front/$(basename $f | tr A-Z a-z); done
for g in grammar:xlatidl:IDL:idlerec acfgram:xlatacf:ACF:acferec; do
    IFS=: read n x t r <<< "$g"
    (cd $G/front && { host midlyacc -his -t "YYCONST " $n.y > /dev/null || true; } &&
     mv $n.C $n.c && mv $n.H $n.h && rm -f $n.I && grep -v "^#.*line" $n.c | tr -d "\r" > $n.tmp &&
     { host midlpg $n.tmp | tr -d "\r" > $n.cxx || true; } && { host midleb - $x.dat $t | tr -d "\r" > ../include/$r.h || true; })
done
# the grammars and their headers where the MIDL20 builds find generated sources
mkdir -p /tmp/f/gen/rpc/midl20/front /tmp/f/gen/rpc/midl20/include
cp $G/front/grammar.cxx $G/front/acfgram.cxx $G/front/grammar.h $G/front/acfgram.h /tmp/f/gen/rpc/midl20/front/
cp $G/include/idlerec.h $G/include/acferec.h /tmp/f/gen/rpc/midl20/include/
objs=
for d in analysis codegen expr support typelib front; do
    s=$(srcs $M/midl20/$d "c|cxx")
    [ $d = front ] && s="$s /tmp/f/gen/rpc/midl20/front/grammar.cxx /tmp/f/gen/rpc/midl20/front/acfgram.cxx"
    ntc $G/$d $M/midl20/$d $(macro $M/midl20/$d C_DEFINES) -- $s
    objs="$objs $G/$d/*.obj"
done
ntcc $G/newarray.obj /work/RASPI/crt/cxx/newarray.cxx
# MIDL links the uuid.lib of NT (front\sources LINKLIBS) for the one GUID of its type library
# generator, IID_ITypeInfo. types\uuid makes uuid.lib with MIDL: until it is made, MIDL is
# linked without it (no IDL of NT has the library block that runs the generator), and
# again once it is.
if [ -f $U/uuid.lib ]; then
    prog midl libc $objs $G/newarray.obj $U/uuid.lib
else
    FORCE=-force prog midl libc $objs $G/newarray.obj
fi
fi

# MIBCC, the MIB compiler of the SDK (net\snmp\mibs\makefile.inc: mib.bin): the library of
# agent\mibcc, its program and the MIB writer of mgmtapi (oidconv.c), as its sources link it
# SORTPP and GENTHNK, the tools of XP that make the thunks of WOW64 (base\wow64\tools; ARM64, x86 programs:
# PLAN-ARM64.md): SORTPP turns the preprocessed headers of Windows into a database of its types and functions,
# GENTHNK expands a template over it into the thunks of the system services. Console programs of NT headers,
# with the library of the two (genlib) compiled in. Made by "make-tools.sh wow64" alone.
if [ "$ONLY" = wow64 ]; then
W=/work/nt/base/wow64/tools
ntc $T/wowgen $W/genlib -I$W -- $W/genlib/genmisc.c $W/genlib/redblack.c
ntc $T/sortpp $W/sortpp -I$W -- $W/sortpp/sortpp.c
FORCE="-force:multiple -stack:1600000" prog sortpp libc $T/sortpp/sortpp.obj $T/wowgen/*.obj $U/ntdll.lib
ntc $T/genthnk $W/genthnk -I$W -- $W/genthnk/genthnk.c
prog genthnk libc $T/genthnk/genthnk.obj $T/wowgen/*.obj $U/ntdll.lib $U/imagehlp.lib
fi
if [ "$ONLY" = mibcc ]; then
D=/work/private/net/snmp/agent
ntc $T/mibcc $D/mibcc $(bash incdirs.sh $D/mgmtapi "$(bash srcmacro.sh $D/mgmtapi/sources INCLUDES)") -- $(srcs $D/mibcc) $D/mibcc/mibcc.c $D/mgmtapi/oidconv.c
prog mibcc libc $T/mibcc/*.obj $U/snmp.lib
fi
'

# the import library of ntdll for the registry tools (its exports take GENSRV's list)
[ -f ../obj/um/ntdll.lib ] || IMPLIB=1 "$B/make-dll.sh" dll/daytona
