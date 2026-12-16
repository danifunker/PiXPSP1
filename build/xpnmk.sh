# The recipes of the XP tree's makefiles, as nmake runs them (sourced in the container by
# xpgen.sh and make-xplib.sh): build/nmk.awk translates a target's recipe into calls of the
# nmk_* functions below, which run in the directory of the makefile in the view of the tree.
# The caller sets V (the view), B (build/), W (a scratch directory) and MACROS (the path macros
# of makefile.plt as paths of the view, srcmacro.sh), and may define togen (where a publish
# goes; the path itself by default) and nmk_obj (an object a makefile has no recipe for, made
# by nmake's inference rule from its .c dependent: nmk_obj OBJ SOURCE).
HOST="bash /work/RASPI/tools/host.sh"
type togen > /dev/null 2>&1 || togen() { echo "$1"; }

nmk_o() { mkdir -p "$(dirname "$1")"; echo "$1"; }
nmk_new() { cat > "$(nmk_o $1)"; }
nmk_add() { cat >> "$(nmk_o $1)"; }
nmk_cat() { cat "$1" >> "$(nmk_o $2)"; }
nmk_type() { cat "$1" > "$(nmk_o $2)"; }
# nmk_publish FILE PLACE...: FILE copied to each PLACE (a place of the view may be a link into the tree: made anew)
nmk_publish() { local s=$1 t; shift; for t; do t=$(togen "$t"); mkdir -p "$(dirname "$t")"; rm -f "$t"; cp "$s" "$t" || return 1; done; }
# (the source by its name in any case: MSG00001.bin, as mc writes msg00001.bin)
# (a source whose directories are written in another case, ..\..\SENS\CONN\IDL\notify.idl: by case_path)
nmk_copy() { local s=$1; [ -e "$s" ] || ! type case_path > /dev/null 2>&1 || s=$(case_path "$s"); [ -e "$s" ] || { local n=$(ls "$(dirname "$s")" 2>/dev/null | grep -ixF -- "$(basename "$s")" | head -1); [ -n "$n" ] && s=$(dirname "$s")/$n; }; cp "$s" "$(nmk_o $(togen $2))"; }
nmk_hextract() {
    local a=()
    while [ $# -gt 0 ]; do
        case $1 in
        -o) a+=(-o "$(nmk_o $2)"); shift 2 ;;
        -lt) a+=(-lt "$2"); shift 2 ;;
        -bt) a+=(-bt "$2" "$3"); shift 3 ;;
        *) a+=("$1"); shift ;;
        esac
    done
    $HOST hextract "${a[@]}" > $W/hextract.log 2>&1 || { cat $W/hextract.log >&2; return 1; }
    ! grep -qi "unable" $W/hextract.log || { cat $W/hextract.log >&2; return 1; }
}
# kbdtool -k LAYOUT: the C source of a keyboard layout in the current directory (cd $(O) before it),
# as win32k embeds the US layout (kbdus.c of ntuser\kernel), by the kbdtool of XP, which names it in
# capitals (KBDUS.C): by the name the rule gives it, as the file system of NT finds it
nmk_kbdtool() { $HOST xpkbdtool "$@" > $W/kbdtool.log 2>&1 || { cat $W/kbdtool.log >&2; return 1; }; local f l; for f in *.[CcHh]; do [ -f "$f" ] || continue; l=$(echo "$f" | tr A-Z a-z); [ "$f" = "$l" ] || mv "$f" "$l"; sed -i "s/\r$//" "$l"; done; return 0; }
# listmung LIST TEMPLATE \> OUT: the template filled with the names of the list (callcf.c of ntuser\kernel,
# its files found whatever the case of their names, ..\..\inc\DAYTONA\$(O)\scf.lst,
# from the list of ntuser\inc)
nmk_listmung() {
    local l=$(case_path "$1") t=$(case_path "$2")
    [ -f "$l" ] || { echo "nmk: no $1" >&2; return 1; }
    $HOST xplistmung "$l" "$t" > $W/listmung.out 2> $W/listmung.log || { cat $W/listmung.log >&2; return 1; }
    tr -d "\r" < $W/listmung.out > "$(nmk_o $4)"
}
# m4 [OPTION]... FILE... > OUT: the macro processor of sdktools (obj/host/M4.EXE), its output in
# the lines of NT, as hsplit reads them after it (the .w headers of DirectX, multimedia\published\dxg);
# include() of the input reads beside it, as from the directory of the component
nmk_m4() {
    local o= args=()
    while [ $# -gt 0 ]; do
        case $1 in
        ">") o=$(nmk_o "$2"); shift 2 ;;
        -*) args+=("$1"); shift ;;
        *) args+=("$(case_path "$1")"); shift ;;
        esac
    done
    [ -n "$o" ] || { echo "nmk: m4 without an output" >&2; return 1; }
    $HOST m4 "${args[@]}" > "$o" 2> $W/m4.log < /dev/null || { cat $W/m4.log >&2; return 1; }
}
# tok [-q] [-v] -f TOKFILE SRC > OUT: the token merge utility of admin\darwin\tools, which the tree has as an x86
# program alone (tok.exe 4.04): each [[Name]] of SRC replaced by the value of the line [[Name]]=value of TOKFILE
# (# begins a comment line there), what is not a token kept as it is; msi.rcv of the version resources of MSI
nmk_tok() {
    local o= t= s=
    while [ $# -gt 0 ]; do
        case $1 in
        ">") o=$(nmk_o "$2"); shift 2 ;;
        -f) t=$(case_path "$2"); shift 2 ;;
        -q|-v) shift ;;
        -*) echo "nmk: tok: option $1 not supported" >&2; return 1 ;;
        *) s=$(case_path "$1"); shift ;;
        esac
    done
    [ -f "$t" ] && [ -f "$s" ] && [ -n "$o" ] || { echo "nmk: tok: no token file, source or output" >&2; return 1; }
    perl -e 'my ($t, $s) = @ARGV; my %v; open(my $f, "<", $t) or die "$t: $!\n";
        while (<$f>) { s/\r?\n$//; next if /^\s*#/ || !/^\[\[([^\]]+)\]\]=(.*)$/; $v{$1} = $2 }
        open($f, "<", $s) or die "$s: $!\n"; binmode $f; binmode STDOUT;
        while (<$f>) { s/\[\[([^\]]+)\]\]/exists $v{$1} ? $v{$1} : "[[$1]]"/ge; print }' "$t" "$s" > "$o"
}
# mc OPTION... FILE.mc: the header, the binary of the messages and the resource script of a message
# file (strid.mc of ntuser\kernel), by the mc of the build
# (the message tables in Unicode, as the mc of XP writes them unless told -A: that of the host is of NT 4.0)
nmk_mc() { local u=-U; case " $* " in *" -A "*) u= ;; esac; $HOST mc $u "$@" > $W/mc.log 2>&1 || { cat $W/mc.log >&2; return 1; }; }
# rc OPTION... FILE.rc: a resource script compiled by the rc of the build, as make-xplib.sh compiles
# those of SOURCES (msi.res and msiENU.res of admin\darwin\src\res: -Fo, -i and -d of nmake's rc)
nmk_rc() {
    local a=() o= s=
    while [ $# -gt 0 ]; do
        case $1 in
        -Fo|-fo|/Fo|/fo) o=$(nmk_o "$2"); shift 2 ;;
        -Fo*|-fo*|/Fo*|/fo*) o=$(nmk_o "${1:3}"); shift ;;
        -i|-I|/i|/I) a+=("-I$2"); shift 2 ;;
        -i*|-I*) a+=("-I${1:2}"); shift ;;
        -d|/d) a+=("-D$2"); shift 2 ;;
        -d*) a+=("-D${1:2}"); shift ;;
        -*) a+=("$1"); shift ;;
        *) s=$(case_path "$1"); shift ;;
        esac
    done
    # (without -Fo, beside the script by its name, as rc writes it: msimsg.res of admin\darwin\src\msitools\msimsg)
    [ -n "$o" ] || o=${s%.*}.res
    [ -f "$s" ] || { echo "nmk: rc: no script $s" >&2; return 1; }
    rc -nologo "${a[@]}" -fo "$o" "$s" < /dev/null > $W/rc.log 2>&1 || { cat $W/rc.log >&2; return 1; }
}
# mapmsg [-a FILE] SYSTEM BASE HEADER [> FILE]: the message definitions of a header as a message
# file, written to FILE or added to that of -a (netmsg.mc of ds\netapi\messages, of ten headers)
nmk_mapmsg() {
    local o= args=()
    while [ $# -gt 0 ]; do
        case $1 in
        -a) args+=(-a "$(nmk_o "$2")"); shift 2 ;;
        ">") o=$(nmk_o "$2"); shift 2 ;;
        *) args+=("$1"); shift ;;
        esac
    done
    if [ -n "$o" ]; then $HOST mapmsg "${args[@]}" > "$o" 2> $W/mapmsg.log
    else $HOST mapmsg "${args[@]}" 2> $W/mapmsg.log; fi < /dev/null || { cat $W/mapmsg.log >&2; return 1; }
}
# munge SCRIPT OPTION... FILE: the substitutions of SCRIPT made in FILE, in place (wdm.mng over
# wdm.nt), its status ignored, as the recipe runs it (-munge)
nmk_munge() { $HOST munge "$@" > $W/munge.log 2>&1 || true; [ -s "${!#}" ] || { cat $W/munge.log >&2; return 1; }; }
# generr OBJ OUT: the error table of rtl (generr.c compiled) as error.h
nmk_generr() { $HOST generr "$1" "$(nmk_o $2)" > $W/generr.log 2>&1 && [ -s "$2" ] || { cat $W/generr.log >&2; return 1; }; }

# nmk_flat FILE: FILE with the files it !INCLUDEs by a relative name in their place, found from its
# directory (ke\mp\makefile.inc: !INCLUDE ..\up\makefile.inc), which nmk.awk does not follow
# (and by a path of the tree a macro of MACROS names, !include $(CCSHELL_DIR)\makefile.inc of the
# shell, whose rules make the registration INF of each of its DLLs; the path in any case)
nmk_flat() {
    NMK_FLAT_MACROS="${MACROS:-}" perl -e 'my %m; for (split /\n/, $ENV{NMK_FLAT_MACROS}) { $m{$1} = $2 if /^(\w+)=(.*)$/ }
        sub ci { my ($p) = @_; return $p if -e $p; my $r = ""; for my $c (grep { $_ ne "" } split m{/}, $p) {
                 if (-e "$r/$c") { $r .= "/$c"; next } opendir(my $d, $r eq "" ? "/" : $r) or return $p;
                 my ($n) = grep { lc $_ eq lc $c } readdir $d; return $p unless defined $n; $r .= "/$n" } $r }
        sub f { my ($p) = @_; open(my $h, "<", $p) or return; (my $dir = $p) =~ s{/[^/]*$}{};
        while (<$h>) { s/\r//; if (/^\s*!\s*include\s+"?([^<\s"]+)"?\s*$/i) { (my $i = $1) =~ tr{\\}{/};
            $i =~ s/\$\((\w+)\)/exists $m{$1} ? $m{$1} : "\$($1)"/ge; $i =~ tr{\\}{/};
            # (not the makefiles of the build itself, makefile.plt and makefile.def: what they define the
            # caller gives, for ARM)
            next if $i =~ m{(^|/)makefile\.(plt|def)$}i;
            if ($i !~ /\$/) { f(ci($i =~ m{^/} ? $i : "$dir/$i")); next } }
            print } }
        f($ARGV[0])' "$1"
}
# nmk DIR MAKEFILE TARGET O: the shell of the recipe of TARGET in DIR of the view, $(O) being O
nmk() {
    local d=$V/$1 o=$4
    nmk_flat $d/$2 > $W/flat.mk
    ( cd $d && NMK_KEEP=" " NMK_MACROS="$MACROS
O=$o
TLB_SWITCHES=/tlb
MAKEDIR=$d
COPYRIGHT_STRING=Copyright (c) Microsoft Corporation. All rights reserved." NMK_TARGET="$3" awk -f $B/nmk.awk $W/flat.mk )
}
# nmk_paths O: stdin with the paths of a recipe as the file system has them: $(O) after a
# directory, ..\..\inc\$(O)\scf.lst of ntuser\kernel, the obj\arm of that directory, as nmake makes
# it of the relative $(O) of the build (here $(O) is the full path of the obj\arm of the
# component); after a full path too, $(WUMODE_PATH)\$(ALT_PROJECT)\$(O) of umode, which the full
# $(O) follows as //work/...; or after a backslash, $(MAKEDIR)\$O\$(@B) of an inline file, whose
# text keeps its backslashes (inetcore\mshtml\types); and the paths of the view in the case of its names, as NT finds them
# whatever their case (Windows\core\umode\DAYTONA of WINCORE_PATH and ALT_PROJECT; a name the
# view lacks is kept)
nmk_paths() {
    O_ABS="$1" VIEW="$V" perl -pe 'sub fix { my ($p) = @_; my $r = $ENV{VIEW}; my @c = split m{/}, substr($p, length $r);
            for my $i (0 .. $#c) { next if $c[$i] eq ""; if (!-e "$r/$c[$i]" && opendir(my $d, $r)) {
            my ($n) = grep { lc $_ eq lc $c[$i] } readdir $d; $c[$i] = $n if defined $n } $r .= "/$c[$i]" } $r }
        s{((?:\.\.?/)+[^\s/]+(?:/[^\s/]+)*)/+\Q$ENV{O_ABS}\E/}{$1/obj/$ENV{A}/}g;
        s{(\S)[/\\]+\Q$ENV{O_ABS}\E(?=[/\\\s;]|$)}{$1/obj/$ENV{A}}g;
        s{(\Q$ENV{VIEW}\E/[^\s"><|]+)}{fix($1)}ge'
}
# run DIR MAKEFILE TARGET O: TARGET as nmake makes it: first the dependents of $(O) the makefile
# has rules for (once each), then its recipe; an object of no recipe from its .c (nmk_obj). A
# target that is there is not made again: the caller starts each pass from an empty $(O). The
# target and its dependents are named as the makefile names them (its rules are found by those
# names), and are where nmk_paths puts them.
made=" "
run() {
    local t c=
    mkdir -p $4
    [ -e "$(echo "$3" | nmk_paths $4)" ] && return 0
    # (nor one the tree has made already, a link of the view into it, which nmake finds up to date:
    # stismsg.h and stismsg.rc of printscan\wia\core\server\makefil0, read only)
    ( cd $V/$1 2>/dev/null && [ -L "$(echo "$3" | nmk_paths $4)" ] ) && return 0
    case $made in *" $1/$2:$3 "*) return 0 ;; esac
    made="$made$1/$2:$3 "
    NMK_RULE=1 nmk "$@" > /dev/null || return 0
    for t in $(NMK_DEPS=1 nmk "$@" | tr -s " \t" "\n\n"); do
        case $(echo "$t" | nmk_paths $4) in
        $4/*) run $1 $2 $t $4 || return 1 ;;
        *.c|*.C) if [ -n "${RUN_ALL:-}" ] && NMK_RULE=1 nmk $1 $2 $t $4 > /dev/null; then run $1 $2 $t $4 || return 1; else c=$t; fi ;;
        # (RUN_ALL, the makefil0 of a directory: each dependent it has a rule for, its directory
        # whichever it is, the elf.h and the stubs of base\eventlog\makefil0)
        *) [ -n "${RUN_ALL:-}" ] && NMK_RULE=1 nmk $1 $2 $t $4 > /dev/null && { run $1 $2 $t $4 || return 1; } ;;
        esac
    done
    nmk "$@" > $W/nmk.raw || { echo "nmk: $1/$2 $3 failed" >&2; return 1; }
    nmk_paths $4 < $W/nmk.raw > $W/nmk.sh
    if [ -n "$c" ] && ! grep -q "^nmk_\|^[a-z]" $W/nmk.sh; then
        case $3 in *.obj) nmk_obj "$3" "$(cd $V/$1 && realpath -m "$c")"; return ;; esac
    fi
    ( cd $V/$1 && . $W/nmk.sh ) < /dev/null || { echo "nmk: $1/$2 $3 failed, running:" >&2; sed "s/^/      /" $W/nmk.sh >&2; return 1; }
}

# copy a + b c: a and b, one after the other, in c, as cmd copies the files it joins, as text (each
# up to its end of file mark, ^Z), the .def of ntdll of its parts; del: files removed
# (a file of Unicode text, UTF-16 with its mark FF FE, joined after one: its mark left out, as cmd does, and not
# cut at a byte 1A, which is half of a character there: the .mof and .mfl of WMI, copyright.mof + the
# halves mofcomp -amendment writes, each with its mark; the CD's wmitimep.mof has the first one only)
nmk_copycat() {
    local b= d f t=$W/copycat.out
    [ "$1" = -b ] && { b=1; shift; }
    d=$1; shift
    : > $t
    for f; do [ -f "$f" ] || { echo "nmk: no $f" >&2; return 1; }
      if [ -n "$b" ]; then cat "$f" >> $t
      elif [ "$(head -c2 "$f" | od -An -tx1 | tr -d ' ')" = fffe ]; then
        if [ -s $t ] && [ "$(head -c2 $t | od -An -tx1 | tr -d ' ')" = fffe ]; then tail -c +3 "$f" >> $t; else cat "$f" >> $t; fi
      else perl -0777 -pe 's/\x1a.*//s' "$f" >> $t; fi
    done
    mv $t "$(nmk_o $d)"
}
nmk_del() { local f; for f; do rm -f "$f"; done; }
# cl (the C_PREPROCESSOR of a recipe, cl -nologo -EP): ARGS \> OUT
nmk_cpp() {
    local a=() o=
    while [ $# -gt 0 ]; do case $1 in '>') o=$2; shift 2 ;; *) a+=("$1"); shift ;; esac; done
    cl "${a[@]}" > "$W/cpp.out" 2> $W/cpp.err || { cat $W/cpp.err >&2; return 1; }
    # (or on the output, in a pipe: the preprocessed .pdl to pdlparse of inetcore\mshtml\types)
    if [ -n "$o" ]; then tr -d '\r' < $W/cpp.out > "$(nmk_o $o)"; else tr -d '\r' < $W/cpp.out; fi
}
# pdlparse, ascparse, nfparse ARG...: the build tools of Trident (inetcore\mshtml\btools), the host tools of
# build/make-xptridenttools.sh; pdlparse reads the preprocessed .pdl on its input
nmk_btool() { local t=$1; shift; $HOST $t "$@" > $W/$t.log 2>&1 || { cat $W/$t.log >&2; return 1; }; }
# binplace FILE...: a file a recipe places among the images of the build (kesvc32.tab of base\\ntdll\\wow6432, the
# table of services the two sides of WOW64 are compared by): into obj/xp/image; options are passed over
nmk_binplace() { local f; for f; do case $f in -*) ;; *) [ ! -f "$f" ] || { mkdir -p /work/RASPI/obj/xp/image; cp "$f" /work/RASPI/obj/xp/image/; } ;; esac; done; return 0; }
# genthnk ARG...: the thunk generator of WOW64. Its -cFILE:NAME and -sFILE:NAME name a file and, after a
# colon, a section of the templates: a file given by its whole path would reach the tool with a drive (Z:),
# and it would take the Z for the file. Those two by their path from here.
nmk_genthnk() {
    local a=() x f
    for x; do
        case $x in
        -[cs]/*:*) f=${x#-?}; a+=("${x:0:2}$(realpath -m --relative-to=. "${f%:*}"):${f##*:}") ;;
        -[cs]/*) a+=("${x:0:2}$(realpath -m --relative-to=. "${x#-?}")") ;;
        *) a+=("$x") ;;
        esac
    done
    $HOST genthnk "${a[@]}" > $W/genthnk.log 2>&1 || { cat $W/genthnk.log >&2; return 1; }
}
# gennt32t, ppm2pps ARG... \> OUT: a host tool that writes its result on its output
nmk_btoolout() {
    local t=$1 a=() o=; shift
    while [ $# -gt 0 ]; do case $1 in ">") o=$2; shift 2 ;; *) a+=("$1"); shift ;; esac; done
    $HOST $t "${a[@]}" > $W/$t.out 2> $W/$t.log || { cat $W/$t.log >&2; return 1; }
    if [ -n "$o" ]; then tr -d "\r" < $W/$t.out > "$(nmk_o $o)"; else tr -d "\r" < $W/$t.out; fi
}
# comphtml GENERATED PUBLISHED...: as comphtml.bat of inetcore\mshtml\types does where the files are not
# to be published (MSHTML_PUBLISH_GENERATED_FILES unset): a file made here that is not the one
# published in the tree is said, and the build goes on
nmk_comphtml() {
    while [ $# -ge 2 ]; do
        cmp -s <(tr -d '\r' < "$1") <(tr -d '\r' < "$(case_path "$2" 2>/dev/null || echo "$2")") ||
            echo "comphtml: warning: $1 is not the one published, $2" >&2
        shift 2
    done
    return 0
}
# gensrv -d O -e EXT -g SERVICES_DIR -B -s STUBS_DIR: the system service stubs and table of
# services.tab by the templates of the machine (ke\arm\services.stb, table.stb), XP's GENSRV;
# the lines of its macros indented, which armasm, after the C preprocessor, takes as
# instructions only there (as PINT does)
nmk_gensrv() {
    local d= a f
    for a; do [ "$d" = next ] && d=$a; [ "$a" = -d ] && d=next; done
    $HOST gensrv "$@" > $W/gensrv.log 2>&1 || { cat $W/gensrv.log >&2; return 1; }
    for f in $d/*.asm; do
        [ -f "$f" ] && sed -i -E "s/\r$//; s/^(STUBS_|SYSSTUBS_|USRSTUBS_|TABLE_|ARGTBL_|ERRTBL_|DECLARE_DISPATCH_COUNT)/        &/" "$f"
    done
    return 0
}

# x.bat ARG...: a batch file of the build of the kind the headers of win32k are made with (ptag.bat
# of ntuser\kernel, dbgtag.bat of w32inc): "for /F "eol=; tokens=1,2,3 delims=," %%I in (%1) do
# @echo TEXT >> %2" lines, each line of the input file split into the tokens %%I, %%J..., the text
# appended to the output; "if exist %2 del %2" and the echo and REM lines of cmd. Any other
# command of a batch file fails.
nmk_bat() {
    local b=$(case_path "$1"); shift
    [ -f "$b" ] || { echo "nmk: no $b" >&2; return 1; }
    perl -e '
        my ($bat, @arg) = @ARGV;
        open(my $f, "<", $bat) or die "nmk_bat: $bat: $!\n";
        my @lines = map { s/\r?\n$//; $_ } <$f>;
        sub arg { my ($s) = @_; $s =~ s/%(\d)/$arg[$1 - 1]/ge; $s }
        for my $l (@lines) {
            next if $l =~ /^\s*$/ || $l =~ /^\s*\@?(rem|echo off|if "%_echo%")/i;
            if ($l =~ /^\s*if exist (\S+) del (\S+)\s*$/i) { unlink arg($2); next }
            if ($l =~ /^\s*for \/F "([^"]*)" %%([A-Za-z]) in \(([^)]*)\) do \@?echo (.*?)\s*>>\s*(\S+)\s*$/i) {
                my ($opt, $var, $in, $text, $out) = ($1, $2, arg($3), $4, arg($5));
                my ($eol) = $opt =~ /eol=(.)/; my ($tok) = $opt =~ /tokens=([\d,]+)/; my ($dl) = $opt =~ /delims=(.*)$/;
                my @t = split(/,/, $tok // "1"); my $re = defined $dl ? qr/[\Q$dl\E]+/ : qr/[ \t]+/;
                open(my $i, "<", $in) or die "nmk_bat: $in: $!\n"; open(my $o, ">>", $out) or die "nmk_bat: $out: $!\n";
                while (my $line = <$i>) {
                    $line =~ s/\r?\n$//; next if defined $eol && substr($line, 0, 1) eq $eol;
                    my @w = grep { $_ ne "" } split($re, $line); next unless @w;
                    my %v; my $c = ord($var); for my $n (@t) { $v{chr($c++)} = $w[$n - 1] // "" }
                    (my $s = $text) =~ s/%%([A-Za-z])/exists $v{$1} ? $v{$1} : "%%$1"/ge;
                    print $o "$s\n";
                }
                next;
            }
            die "nmk_bat: $bat: $l: not a command it runs\n";
        }' "$b" "$@"
}

# midl OPTION... FILE: an interface of a recipe compiled by XP MIDL (build/make-xpmidl.sh), its C
# preprocessor that of the build (-cpp_cmd, MIDLCPP.EXE), an include path of several directories
# (-Ia;b, which nmk.awk keeps one argument) given one by one
nmk_midl() {
    local a=() x p c=
    while [ $# -gt 0 ]; do
        case $1 in
        -cpp_cmd) a+=(-cpp_cmd /work/RASPI/obj/host/MIDLCPP.EXE); c=1; shift 2 ;;
        -I) x=$2; shift 2; for p in $(echo "$x" | tr ";" " "); do a+=("-I$p"); done ;;
        -I*) x=${1#-I}; shift; for p in $(echo "$x" | tr ";" " "); do a+=("-I$p"); done ;;
        *) a+=("$1"); shift ;;
        esac
    done
    # (a recipe that names no preprocessor has cl, which build.exe finds on its path)
    [ -n "$c" ] || a=(-cpp_cmd /work/RASPI/obj/host/MIDLCPP.EXE "${a[@]}")
    # (a type library a recipe imports, importlib("activeds.tlb") of the providers of ADSI: among those the
    # build has made, obj/xp/image, looked for after the directories the recipe names)
    a+=(-I/work/RASPI/obj/xp/image)
    $HOST xpmidl "${a[@]}" < /dev/null > $W/midl.log 2>&1 && ! grep -q "error MIDL\|fatal error" $W/midl.log && return 0
    # (a type library the OLE of the host cannot write, MIDL2020: the interface once more without it, as
    # make-xplib.sh compiles those of SOURCES; the image takes that of the CD image, tools/xptlb.pl:
    # mshtml.tlb of inetcore\mshtml\types, of which the same run makes mshtml.h and its stubs)
    if grep -q "MIDL2020" $W/midl.log; then
        local b=() i
        for ((i = 0; i < ${#a[@]}; i++)); do case ${a[i]} in -tlb) i=$((i + 1)) ;; *) b+=("${a[i]}") ;; esac; done
        $HOST xpmidl -notlb "${b[@]}" < /dev/null > $W/midl.log 2>&1 && ! grep -q "error MIDL\|fatal error" $W/midl.log &&
            { echo "   midl: no type library (the OLE of the host cannot write it)" >&2; return 0; }
    fi
    cat $W/midl.log >&2; return 1
}
# hsplit (the public and the private part of a header, shell\published\inc): -o names its two outputs
nmk_hsplit() {
    local a=()
    while [ $# -gt 0 ]; do
        case $1 in
        -[Oo]) a+=(-o "$(nmk_o $2)" "$(nmk_o $3)"); shift 3 ;;
        -[Cc]|-[Ll][Tt]?) a+=("$1" "$2"); shift 2 ;;
        -[Bb][Tt]?) a+=("$1" "$2" "$3"); shift 3 ;;
        *) a+=("$1"); shift ;;
        esac
    done
    # (that of XP where the tools have it: the .w files of the shell)
    local t=hsplit x; [ -f /work/RASPI/obj/host/XPHSPLIT.EXE ] && [ -z "${NMK_NT4_HSPLIT:-}" ] && t=xphsplit
    # (and for a recipe with an extract file, -x, which the hsplit of NT 4.0 does not have: winbase.w)
    for x in "${a[@]}"; do case $x in -[Xx]|-[Xx][Aa]) [ -f /work/RASPI/obj/host/XPHSPLIT.EXE ] && t=xphsplit ;; esac; done
    $HOST $t "${a[@]}" > $W/hsplit.log 2>&1 || { cat $W/hsplit.log >&2; return 1; }
}
# IF EXIST name: the file there, by its name in any case (what MIDL wrote)
nmk_exists() { [ -e "$1" ] || [ -n "$(ls "$(dirname "$1")" 2>/dev/null | grep -ixF -- "$(basename "$1")" | head -1)" ]; }
# md, delnode, rename, echo (what a recipe says, nothing to make), lib (a library of objects or of a .def)
nmk_md() { local f; for f; do mkdir -p "$f" || return 1; done; }
nmk_delnode() { local f; for f; do case $f in -*|/[A-Za-z]) ;; *) rm -rf "$f" ;; esac; done; }
nmk_rename() { mv "$1" "$(dirname "$1")/$2"; }
# move FILE PLACE: the file to another name or directory (msg.h of the FTP service, made as tmp.h)
nmk_move() { local d=$2; [ -d "$d" ] && d=$d/$(basename "$1"); mv -f "$1" "$(nmk_o "$d")"; }
nmk_echo() { mkdir -p "$(dirname "$2")"; if [ "$1" = -a ]; then printf "%s\r\n" "$3" >> "$2"; else printf "%s\r\n" "$3" > "$2"; fi; }
nmk_lib() { local a r= b=(); for a; do if [ "$a" = @- ]; then r=$(cat); else b+=("$a"); fi; done; lib -nologo -machine:$MACH "${b[@]}" $r > $W/lib.log 2>&1 || { cat $W/lib.log >&2; return 1; }; }
# shfusion2 FILE: the header FILE with its isolation aware stubs, on stdout (tools\shfusion2.bat of
# the tree, a Perl script in a batch file)
# (as the Perl of today and a path of this file system take it: its "pop(ARGV)" of Perl 5.6, the header
# named by a path with / and in its own case)
nmk_shfusion2() {
    tr -d "\r" < /work/nt/tools/shfusion2.bat |
        sed -E -e "s/\b(pop|shift)\(ARGV\)/\1(@ARGV)/g" -e "s/^\\\$headerName = MakeLower\(\\\$ARGV\[0\]\);/\$headerName = \$ARGV[0];/" \
               -e "s/^if \(\\\$headerName =~ \/\\\\\\\\\/\)/if (\$headerName =~ m{[\\\\\\\\\/]})/" \
               -e "s/\(\\\$headerName =~ \/\.\+\\\\\\\\\(\.\+\)\/\)/(\$headerName =~ m{.+[\\\\\\\\\/](.+)})/" > $W/shfusion2.pl
    # (its files are read as on Windows, without their carriage returns)
    PERLIO=:crlf perl -I/work/RASPI/obj/host/perl -x $W/shfusion2.pl "$@"
}
# wcshdr IN OUT, ws2hdr IN OUT: the filters of the tree ("-" for a pipe), as mkgen.sh has them
type nmk_wcshdr > /dev/null 2>&1 || {
nmk_filter() {
    local t=$1 i=$2 o=$3
    if [ "$i" = - ]; then $HOST $t; else $HOST $t < "$i"; fi | if [ "$o" = - ]; then cat; else cat > "$(nmk_o "$o")"; fi
}
nmk_wcshdr() { nmk_filter wcshdr "$@"; }
nmk_ws2hdr() { nmk_filter ws2hdr "$@"; }
}
# cleaninf [-w] IN OUT: the INF, its comments left in
nmk_cleaninf() { local a=("$@"); cp "${a[-2]}" "$(nmk_o "${a[-1]}")"; }
# link -dump -symbols LIB...: the symbol tables of libraries on the output, by the linker of the
# compiler (the export list of a NET UI DLL, admin\netui\common\src\dll3: its source libraries,
# ..\..\collect\collect\$(O)\uicollct.lib, each a library of a component as make-xplib.sh writes it
# in obj/xp/lib); no other link runs in a recipe (-dump first, as the linker takes it)
nmk_link() {
    case "$1 $2" in [-/][Dd][Uu][Mm][Pp]\ [-/][Ss][Yy][Mm][Bb][Oo][Ll][Ss]) shift 2 ;; *) echo "nmk: link $* is not supported" >&2; return 1 ;; esac
    local a p c f l=()
    for a; do
        # (the view named as it is and as its links resolve: obj is a link to another disk)
        p=$(realpath -m "$a"); c=${p#$(realpath -m "$V")/}; c=${c#$V/}; c=${c%%/obj/$A/*}
        f=$(find /work/RASPI/obj/xp/lib/$c -maxdepth 1 -iname "$(basename "$p")" 2>/dev/null | head -1)
        [ -n "$f" ] || { echo "nmk: library $a not built yet ($c)" >&2; return 1; }
        l+=("$f")
    done
    link -dump -nologo -symbols "${l[@]}" | tr -d "\r"
}
# qgrep [-v] PATTERN: the lines of the input with (without) the text
nmk_qgrep() { local v=; [ "$1" = -v ] && { v=-v; shift; }; grep $v -F -e "$1"; return 0; }
# uixport [-s|-ia64] -h:HEADER -o:DEF: the export list of a NET UI DLL from the symbols on its input
# and the head of the .def (sdktools\uixport, the host tool obj/host/UIXPORT.EXE)
nmk_uixport() {
    local a args=()
    for a; do case $a in -o:*) args+=("-o:$(nmk_o "${a#-o:}")") ;; *) args+=("$a") ;; esac; done
    $HOST uixport "${args[@]}" > $W/uixport.log 2>&1 || { cat $W/uixport.log >&2; return 1; }
}
# gidl ARGS: the stub and super classes of DirectUser gadgets (stub.cpp, super.cpp, stub.h, super.h); the
# template (-t$(NTMAKEENV)\DirectMT.gml) by the view of the tree, where the port has its version of it
nmk_gidl() { local a=() x; for x; do case $x in -t/work/nt/*) x=-t/work/RASPI/obj/xp/tree/${x#-t/work/nt/} ;; esac; a+=("$x"); done; perl /work/RASPI/tools/xpgidl.pl "${a[@]}"; }
