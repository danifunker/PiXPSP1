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
# generr OBJ OUT: the error table of rtl (generr.c compiled) as error.h
nmk_generr() { $HOST generr "$1" "$(nmk_o $2)" > $W/generr.log 2>&1 && [ -s "$2" ] || { cat $W/generr.log >&2; return 1; }; }

# nmk DIR MAKEFILE TARGET O: the shell of the recipe of TARGET in DIR of the view, $(O) being O
nmk() {
    local d=$V/$1 o=$4
    ( cd $d && NMK_KEEP=" " NMK_MACROS="$MACROS
O=$o
COPYRIGHT_STRING=Copyright (c) Microsoft Corporation. All rights reserved." NMK_TARGET="$3" awk -f $B/nmk.awk $d/$2 )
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
