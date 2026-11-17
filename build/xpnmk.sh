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
nmk_copy() { cp "$1" "$(nmk_o $(togen $2))"; }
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
# munge SCRIPT OPTION... FILE: the substitutions of SCRIPT made in FILE, in place (wdm.mng over
# wdm.nt), its status ignored, as the recipe runs it (-munge)
nmk_munge() { $HOST munge "$@" > $W/munge.log 2>&1 || true; [ -s "${!#}" ] || { cat $W/munge.log >&2; return 1; }; }
# generr OBJ OUT: the error table of rtl (generr.c compiled) as error.h
nmk_generr() { $HOST generr "$1" "$(nmk_o $2)" > $W/generr.log 2>&1 && [ -s "$2" ] || { cat $W/generr.log >&2; return 1; }; }

# nmk_flat FILE: FILE with the files it !INCLUDEs by a relative name in their place, found from its
# directory (ke\mp\makefile.inc: !INCLUDE ..\up\makefile.inc), which nmk.awk does not follow
nmk_flat() {
    perl -e 'sub f { my ($p) = @_; open(my $h, "<", $p) or return; (my $dir = $p) =~ s{/[^/]*$}{};
        while (<$h>) { s/\r//; if (/^\s*!\s*include\s+([^\$<\s]+)\s*$/i) { (my $i = $1) =~ tr{\\}{/}; f("$dir/$i"); next } print } }
        f($ARGV[0])' "$1"
}
# nmk DIR MAKEFILE TARGET O: the shell of the recipe of TARGET in DIR of the view, $(O) being O
nmk() {
    local d=$V/$1 o=$4
    nmk_flat $d/$2 > $W/flat.mk
    ( cd $d && NMK_KEEP=" " NMK_MACROS="$MACROS
O=$o
COPYRIGHT_STRING=Copyright (c) Microsoft Corporation. All rights reserved." NMK_TARGET="$3" awk -f $B/nmk.awk $W/flat.mk )
}
# run DIR MAKEFILE TARGET O: TARGET as nmake makes it: first the dependents of $(O) the makefile
# has rules for (once each), then its recipe; an object of no recipe from its .c (nmk_obj). A
# target that is there is not made again: the caller starts each pass from an empty $(O).
made=" "
run() {
    local t c=
    mkdir -p $4
    [ -e "$3" ] && return 0
    case $made in *" $1/$2:$3 "*) return 0 ;; esac
    made="$made$1/$2:$3 "
    NMK_RULE=1 nmk "$@" > /dev/null || return 0
    for t in $(NMK_DEPS=1 nmk "$@" | tr -s " \t" "\n\n"); do
        case $t in $4/*) run $1 $2 $t $4 || return 1 ;; *.c|*.C) c=$t ;; esac
    done
    nmk "$@" > $W/nmk.sh || { echo "nmk: $1/$2 $3 failed" >&2; return 1; }
    if [ -n "$c" ] && ! grep -q "^nmk_\|^[a-z]" $W/nmk.sh; then
        case $3 in *.obj) nmk_obj "$3" "$(cd $V/$1 && realpath -m "$c")"; return ;; esac
    fi
    ( cd $V/$1 && . $W/nmk.sh ) < /dev/null || { echo "nmk: $1/$2 $3 failed" >&2; return 1; }
}

# copy a + b c: a and b, one after the other, in c, as cmd copies the files it joins, as text (each
# up to its end of file mark, ^Z), the .def of ntdll of its parts; del: files removed
nmk_copycat() {
    local d=$1 f t=$W/copycat.out; shift
    : > $t
    for f; do [ -f "$f" ] || { echo "nmk: no $f" >&2; return 1; }; perl -0777 -pe 's/\x1a.*//s' "$f" >> $t; done
    mv $t "$(nmk_o $d)"
}
nmk_del() { local f; for f; do rm -f "$f"; done; }
# cl (the C_PREPROCESSOR of a recipe, cl -nologo -EP): ARGS \> OUT
nmk_cpp() {
    local a=() o=
    while [ $# -gt 0 ]; do case $1 in '>') o=$2; shift 2 ;; *) a+=("$1"); shift ;; esac; done
    cl "${a[@]}" > "$W/cpp.out" 2> $W/cpp.err || { cat $W/cpp.err >&2; return 1; }
    tr -d '\r' < $W/cpp.out > "$(nmk_o $o)"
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
        [ -f "$f" ] && sed -i -E "s/\r$//; s/^(STUBS_|SYSSTUBS_|USRSTUBS_|TABLE_|ARGTBL_)/        &/" "$f"
    done
    return 0
}
