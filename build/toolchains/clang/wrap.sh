#!/bin/bash
# wrap.sh: the tools of LLVM under the names and with the options of Microsoft's (cl, link, lib, rc, cvtres), for
# the platforms Microsoft has no compiler for. build/msvc.sh makes a link of each name to this file and puts them
# first in the path, as it puts Microsoft's own there for ARM: the build scripts call "cl" and "link" and do not
# know which they get. What is written here is only what the two sets do not have in common.
#   RV: PIXP_TRIPLE, PIXP_CPUFLAGS, MACH from build/platforms/<platform>.conf; LLVM in /opt/clang
t=$(basename "$0") L=/opt/clang/bin
export LD_PRELOAD=/opt/clang/winpath.so
a=() f=() next= pre=
case $t in
cl)
    for x; do
        if [ "$next" = FI ]; then a+=("-FI$x"); next=; continue; fi
        if [ -n "$next" ]; then f+=("$next" "$x"); next=; continue; fi
        case $x in
        # (the name of a source is no option, though it begins with "/": it goes behind "--")
        -Tc|/Tc|-Tp|/Tp) next=$x ;;
        # (-FI FILE in two words: the option and its file are one to clang-cl)
        -FI|/FI) next=FI ;;
        -EP|/EP|-E|/E|-P|/P) pre=1; a+=("$x") ;;
        -Zc:forScope-|-Zc:tlsGuards-|-Zc:sizedDealloc-|-bigobj|-MP*) ;;          # as it is without, or nothing to it
        [-/]D\"*\") x=${x#??\"}; a+=("-D${x%\"}") ;;      # -D"WIN32" as a sources file writes it: Microsoft's removes the quotes
        /*) if [ -f "$x" ]; then f+=(-- "$x"); else a+=("$x"); fi ;;
        *) a+=("$x") ;;
        esac
    done
    # (a file with a suffix that says nothing, ntdll.pp or an .src, is C to Microsoft's preprocessor. This one takes
    # it for something to link, and the output is empty, without an error)
    if [ -n "$pre" ]; then
        for i in "${!a[@]}"; do
            case ${a[i]} in -*) ;; *.[cC]|*.[cC][pPxX][pPxX]|*.[cC][cC]) ;; *) [ ! -f "${a[i]}" ] || { f=(-Tc "${a[i]}" "${f[@]}"); unset "a[i]"; } ;; esac
        done
        for ((i = 0; i < ${#f[@]}; i++)); do
            [ "${f[i]}" != -- ] || case ${f[i+1]} in *.[cC]|*.[cC][pPxX][pPxX]|*.[cC][cC]) ;; *) f[i]=-Tc ;; esac
        done
    fi
    [ -n "$pre" ] || a+=(-FI"$(dirname "$(readlink -f "$0")")/after.h")
    # -fasynchronous-unwind-tables: every function is to be walked, not those with a handler alone. The rest of the
    # first line is the language of Visual C++ 7, which the tree is written in. -fcommon: a variable of C declared in
    # several sources without a value is one variable, as the kernel's headers count on. (The warnings are last, over the -W3
    # and -WX of the tree: a function without a declaration is the one to see, as its result is cut to 32 bits)
    # A 32-bit value shifted by 32 and more is an error: Microsoft's compiler leaves it to the processor, which
    # shifts by the count less 32, and clang makes nothing definite of it ("High << 32 | Low" was neither half).
    # A table of no size ("int m[0]" at the end of a structure) given values keeps them with Microsoft's compiler;
    # clang drops them in C with a warning alone: an error, and the structure is to say m[]
    # -fno-strict-return: a function of C++ that ends without the value it declares goes on to its caller
    # -no-enable-noundef-analysis: a variable without a value may be given to a function that does not look at it, as
    # the sources do (the AVL tables of RTL). Clang takes that as proof that the path is never taken and removes the
    # test that leads to it
    # -fno-operator-names: and, or, not are names like any other (the union of public\sdk\inc\query.h)
    # -fno-ms-cxx-eh4: the tables of C++ exceptions of version 3, which the run-time of the tree reads
    cmd=($L/clang-cl --target=$PIXP_TRIPLE $PIXP_CPUFLAGS -fms-compatibility-version=13.10 -Zc:sizedDealloc- \
        -clang:-fasynchronous-unwind-tables -clang:-fno-strict-aliasing -clang:-fno-delete-null-pointer-checks -clang:-fwrapv -clang:-fcommon -clang:-fno-strict-return -clang:-fno-ms-cxx-eh4 -Xclang -no-enable-noundef-analysis -Xclang -fno-operator-names \
        "${a[@]}" -Wno-everything -Wimplicit-function-declaration -Wno-error -Werror=shift-count-overflow -Werror=excess-initializers "${f[@]}")
    # (throw and try in a source compiled without -GX are a warning to Microsoft's compiler, C4530, and work but for
    # the destructors; clang refuses them. Such a source is compiled again with the option)
    case " ${a[*]} " in *" -E "*|*" /E "*|*" -EP "*|*" /EP "*|*" -P "*|*" /P "*) exec "${cmd[@]}" ;; esac
    e=$(mktemp); "${cmd[@]}" 2> "$e"; r=$?
    if [ $r != 0 ] && grep -q "with exceptions disabled" "$e"; then cmd=("${cmd[@]:0:1}" -EHsc "${cmd[@]:1}"); "${cmd[@]}" 2> "$e"; r=$?; fi
    # (with a directory build-state/ccfail in the mirror, the command of each source that fails is left there, to be
    # run again with another compiler without the build around it: tools/rv64/ccfail.sh)
    if [ $r != 0 ] && [ -d /work/RASPI/build-state/ccfail ]; then
        { printf 'cd %q\n' "$PWD"; printf '%q ' "${cmd[@]}"; echo; } > "/work/RASPI/build-state/ccfail/$(printf '%s ' "$PWD" "${cmd[@]}" | md5sum | cut -c1-16).sh"
    fi
    cat "$e" >&2; rm -f "$e"; exit $r ;;
link)
    case ${1:-} in -dump|/dump|-DUMP|/DUMP) shift; exec "$(dirname "$0")/dumpbin" "$@" ;; esac
    # (-cetcompat says nothing to these processors. It makes a second record in the debug directory, of a type no
    # tool of 2001 knows: tools/pe2img puts the record the NT build has there in its place, as it does with the
    # ones Microsoft's linker leaves)
    # Data merged into INIT: Microsoft's linker makes the section writable, lld leaves it code and the first write to a
    # variable there is a fault. It stays a section of its own, freed after the start like INIT
    # The entry point is asked for by name too (-include): lld looks for it last, and a run-time library then gave
    # wwincrt0.obj for the first name its startup objects share, _amsg_exit, to a DLL: "wWinMain" missing in 48 images
    for x; do case ${x,,} in [-/]entry:?*) f+=("-include:${x#?entry:}") ;; esac; done
    for x; do case ${x,,} in [-/]machine:*) ;; [-/]merge:initdata=init) a+=(-section:INITDATA,RWD) ;; [-/]debug|[-/]debug:full) a+=("$x" -cetcompat) ;; *) a+=("$x") ;; esac; done
    exec $L/lld-link -machine:$MACH "${f[@]}" "${a[@]}" ;;
lib)
    # (*.obj of a directory without one, a library made of libraries: nothing to Microsoft's)
    for x; do case ${x,,} in [-/]machine:*) ;; *\**) [ ! -e "$x" ] || a+=("$x") ;; *) a+=("$x") ;; esac; done
    exec $L/llvm-lib -machine:$MACH "${a[@]}" ;;
dumpbin)
    # (-symbols alone is asked for: a line each, "... UNDEF|SECTn ... External | NAME", as the scripts read it; a function has
    # "()" there, which uixport wants of an export: netui0.dll to netui2.dll were empty without)
    for x; do case $x in -*) ;; *) f+=("$x") ;; esac; done
    $L/llvm-nm --no-sort --format=posix "${f[@]}" 2> /dev/null | awk 'NF >= 2 && $2 ~ /^[A-Zw]$/ { printf "000 00000000 %s notype %s   External     | %s\n", ($2 == "U" || $2 == "w") ? "UNDEF" : "SECT1", $2 == "T" ? "()" : "  ", $1 }' ;;
rc)
    # (Microsoft's own, which makes resources for any processor and is in the container for its other tools. LLVM's
    # knows no arithmetic on a name, no second quote of a path and no codepage of the tree's dialogs: 75 components)
    unset LD_PRELOAD; exec /usr/local/bin/wine-msvc rc "$@" ;;
cvtres) exec $L/llvm-cvtres "$@" ;;
undname) exec $L/llvm-undname "$@" ;;
*) echo "wrap.sh: no tool $t" >&2; exit 127 ;;
esac
