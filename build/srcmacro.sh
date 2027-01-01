#!/bin/bash
# Print the value of a macro in an NT SOURCES file as nmake reads it under build.exe:
# the MAKEFILE of the component first, up to its include of makefile.def, where the
# SOURCES is read (a NET UI makefile includes its rules.mk there); !include files read
# (names resolved case-insensitively, from the directory of the including file, then
# from those of the files including it), !IF/!IFDEF/!IFNDEF/!ELSE/!ELSEIF/!ENDIF
# conditionals taken, !UNDEF, continuation lines joined and $(NAME) and $N (a name of
# one letter) references to defined macros expanded; others, such as $(BASEDIR), are
# kept. NTMAKEENV is defined, NTDEBUG is not (a free build: FREEBUILD is 1, as
# makefile.plt sets it) and no architecture macro (MIPS, ALPHA, 386, PPC)
# is. SRCMACROS="NAME=value ..." defines the macros nmake would take from the
# environment (CRTLIBTYPE). The port's version of a SOURCES (portdir.sh: a component
# built without a part the tree has no source of) is read in its place, its includes
# resolved from the directory of the tree's. After the SOURCES come the macros makefile.def
# sets from them for a component of MFC (mfc()).
# Usage: srcmacro.sh SOURCES NAME       (NAME * prints every macro as NAME=value)
resolve() {
    local p= c n q=$2
    # (from the root, name by name: the directory too may be named in another case than the tree has it,
    # \nt\COM\ole32 of com\project.mk, whose daytona.inc includes the ole.inc beside it)
    case $2 in /*) ;; *) q=$1/$2 ;; esac
    # (the ".." taken out first, by the names alone, as Windows reads a path: the directory before one
    # may be the port's alone, base\hals\halarm, of which ..\project.mk is that of the tree)
    local l=
    for c in $(echo "$q" | tr '\\/' '  '); do
        case $c in ..) l=${l% *} ;; .) ;; *) l="$l $c" ;; esac
    done
    for c in $l; do
        case $c in
        # (nmake's "sources." is the file sources: a trailing dot names a file of no extension)
        *) c=${c%.}; n=$(ls "${p:-/}" 2>/dev/null | grep -ix -- "$c" | head -1); [ -n "$n" ] || return 1; p=$p/$n ;;
        esac
    done
    echo "$p"
}
# a file the port alone has (portdir.sh), as one of the tree: the SOURCES the MFC 4.2 DLLs share
portfile() {
    local p
    case $2 in /*) p=$2 ;; *) p=$1/$2 ;; esac
    p=$(bash "$(dirname "$0")/portdir.sh" "$(realpath -m "$(echo "$p" | tr '\\' / | sed "s/\\.\$//")")")
    [ -f "$p" ] && echo "$p"
}
[ "$1" = --resolve ] && { resolve "$2" "$3" || portfile "$2" "$3"; exit; }
# (in the XP tree the port's version of a file comes first: its makefile.def, the arm\sources
# of a component)
[ "$1" = --resolve-port ] && { portfile "$2" "$3" || resolve "$2" "$3"; exit; }
# (a component of the port alone, whose directory the tree lacks: the MFC 4.2 DLLs, which NT's
# build did not make, in a directory of the tree's MFC sources)
src=$(cd "$(dirname "$1")" 2>/dev/null && pwd || realpath -m "$(dirname "$1")")/$(basename "$1")
mk=$(ls "$(dirname "$src")" 2>/dev/null | grep -ix makefile | head -1) && mk=$(dirname "$src")/$mk || mk=
# (or the port's, read as from the tree's directory, which the tree left empty: the parts of
# adminapp of NET UI, whose makefile defines UI for the rules.mk of the tree it includes)
[ -f "$mk" ] || { mk=$(bash "$(dirname "$0")/portdir.sh" "$(dirname "$src")")/makefile; [ -f "$mk" ] || mk=; }
port=$(bash "$(dirname "$0")/portdir.sh" "$(dirname "$src")")/$(basename "$src" | tr A-Z a-z)
[ -f "$port" ] || port=$src
# (or the one the build made, in a directory the tree leaves empty: ntuser\kbd\tmp\kbdus)
[ -f "$port" ] || [ ! -f "/tmp/f/gen/${src#/work/private/}" ] || port=/tmp/f/gen/${src#/work/private/}
# The XP tree (/work/nt) is read as nmake reads it under XP's build.exe: the makefile.def of
# its tools (the port's, with the ARM machine: ported/tools) is read whole, with makefile.plt,
# project.mk, the SOURCES and the arm\sources of the component (the port's: ARM_SOURCES), and
# the port's armmk.inc. Macros are kept as defined and expanded when used (a definition that
# names itself, X=$(X) y, takes its value then), $(X:a=b) substitutes, an undefined macro is
# empty, and conditions are nmake's expressions (EXIST, [command], comparisons, parentheses).
case $src in /work/nt/*) xp=1 ;; *) xp=${SRCXP:-0} ;; esac
awk -v k="$2" -v self="$0" -v src="$src" -v port="$port" -v mk="$mk" -v xp=$xp '
function expand(s, d,    out, name, i, sb, a, b, v, rs, rl) {
    if (xp) {
        if (d > 40) return s
        out = ""
        while (match(s, /\$(\$|\([A-Za-z0-9_]+(:[^)]*)?\)|[A-Za-z0-9_@*<?])/)) {
            # (RSTART and RLENGTH of this match: the expansion of the value matches again)
            rs = RSTART; rl = RLENGTH
            name = substr(s, rs + 1, rl - 1); sb = ""
            if (rl > 2) {
                name = substr(name, 2, rl - 3)
                if ((i = index(name, ":")) > 0) { sb = substr(name, i + 1); name = substr(name, 1, i - 1) }
            }
            if (name == "$") v = "$"
            else if (name == "MAKEDIR") v = cwd
            else v = (name in mac) ? expand(mac[name], d + 1) : ""
            if (sb != "" && (i = index(sb, "=")) > 0) v = subst(v, substr(sb, 1, i - 1), substr(sb, i + 1))
            out = out substr(s, 1, rs - 1) v
            s = substr(s, rs + rl)
        }
        return out s
    }
    out = ""
    while (match(s, /\$(\$|\([A-Za-z0-9_]+\)|[A-Za-z0-9_])/)) {
        name = substr(s, RSTART + 1, RLENGTH - 1)
        if (RLENGTH > 2) name = substr(name, 2, RLENGTH - 3)
        # ($$, a dollar, is kept)
        out = out substr(s, 1, RSTART - 1) ((name in mac) ? mac[name] : substr(s, RSTART, RLENGTH))
        s = substr(s, RSTART + RLENGTH)
    }
    return out s
}
# $(X:a=b): every a of the value b, as nmake substitutes (a literal string, case-sensitive)
function subst(v, a, b,    out, i) {
    if (a == "") return v
    # (a directory cut from MAKEDIR, ROOT=$(MAKEDIR:\xml\dll=) of the XML parser: the value has
    # the separators of the host)
    if (index(v, a) == 0 && index(a, "\\") > 0 && substr(v, 1, 1) == "/") gsub(/\\/, "/", a)
    out = ""
    while ((i = index(v, a)) > 0) { out = out substr(v, 1, i - 1) b; v = substr(v, i + length(a)) }
    return out v
}
# nmake expressions of the XP tree: || && ! == != < > <= >=, parentheses, defined(X), exist(path),
# "strings", numbers (0x hex too) and [command] (taken as one that succeeded: false)
function xnum(v) { return v ~ /^-?[0-9]+$/ || v ~ /^0[xX][0-9A-Fa-f]+$/ }
function xval(v,    n, i) {
    if (v !~ /^0[xX]/) return v + 0
    n = 0; v = tolower(substr(v, 3))
    for (i = 1; i <= length(v); i++) n = n * 16 + index("0123456789abcdef", substr(v, i, 1)) - 1
    return n
}
function xtrue(v) { return xnum(v) ? xval(v) != 0 : (v != "" && v != "0") }
function xtok(s,    c, w, n, j) {
    nt = 0; tp = 1
    while (s != "") {
        if (match(s, /^[ \t]+/)) { s = substr(s, RLENGTH + 1); continue }
        # (the backslash of a continued line, joined)
        if (match(s, /^\\([ \t]+|$)/)) { s = substr(s, RLENGTH + 1); continue }
        c = substr(s, 1, 2)
        if (c == "||" || c == "&&" || c == "==" || c == "!=" || c == "<=" || c == ">=") { tk[++nt] = c; s = substr(s, 3); continue }
        c = substr(s, 1, 1)
        if (c == "(" || c == ")" || c == "!" || c == "<" || c == ">") { tk[++nt] = c; s = substr(s, 2); continue }
        if (c == "\"") { j = index(substr(s, 2), "\""); if (!j) j = length(s); tk[++nt] = "S" substr(s, 2, j - 1); s = substr(s, j + 2); continue }
        if (c == "[") { j = index(s, "]"); if (!j) j = length(s); tk[++nt] = "N0"; s = substr(s, j + 1); continue }
        match(s, /^[^ \t()!<>=|&"]+/)
        if (RLENGTH <= 0) { s = substr(s, 2); continue }
        w = substr(s, 1, RLENGTH); s = substr(s, RLENGTH + 1)
        if ((tolower(w) == "defined" || tolower(w) == "exist" || tolower(w) == "exists") && match(s, /^[ \t]*\(/)) {
            s = substr(s, RLENGTH + 1); n = 1; j = 0
            while (n > 0 && j < length(s)) { j++; c = substr(s, j, 1); if (c == "(") n++; else if (c == ")") n-- }
            tk[++nt] = (tolower(w) == "defined" ? "D" : "E") trim(substr(s, 1, j - 1)); s = substr(s, j + 1)
            continue
        }
        tk[++nt] = "S" w
    }
}
function xor(    v) { v = xand(); while (tp <= nt && tk[tp] == "||") { tp++; v = xand() || v } return v }
function xand(    v) { v = xtrue(xcmp()); while (tp <= nt && tk[tp] == "&&") { tp++; v = xtrue(xcmp()) && v } return v }
function xcmp(    a, b, op) {
    a = xun()
    if (tp <= nt && (tk[tp] == "==" || tk[tp] == "!=" || tk[tp] == "<" || tk[tp] == ">" || tk[tp] == "<=" || tk[tp] == ">=")) {
        op = tk[tp++]; b = xun()
        if (xnum(a) && xnum(b)) { a = xval(a); b = xval(b) }
        if (op == "==") return a == b; if (op == "!=") return a != b
        if (op == "<") return a < b; if (op == ">") return a > b
        if (op == "<=") return a <= b; return a >= b
    }
    return a
}
function xun(    t, v, cmd, r) {
    if (tp > nt) return ""
    t = tk[tp++]
    if (t == "!") return !xtrue(xun())
    if (t == "(") { v = xor(); if (tp <= nt && tk[tp] == ")") tp++; return v }
    if (t ~ /^D/) return (substr(t, 2) in mac) ? 1 : 0
    if (t ~ /^E/) {
        t = substr(t, 2); gsub(/"/, "", t)
        cmd = "bash \"" self "\" --resolve-port \"" cwd "\" \"" t "\""
        r = ""; cmd | getline r; close(cmd)
        return r != "" ? 1 : 0
    }
    if (t ~ /^N/) return substr(t, 2) + 0
    return substr(t, 2)
}
function xcond(s) { xtok(expand(s)); return xtrue(xor()) }
function trim(s) { gsub(/^[ \t]+|[ \t]+$/, "", s); return s }
function term(s,    a, op) {
    s = trim(s)
    if (s ~ /^!/) return !term(substr(s, 2))
    if (s ~ /^EXIST\(/ || s ~ /^exist\(/) return 0
    if (tolower(s) ~ /^defined[ \t]*\(/) {
        a = s; sub(/^[^(]*\([ \t]*/, "", a); sub(/[ \t]*\).*$/, "", a)
        return a in mac
    }
    if (match(s, /(==|!=)/)) {
        op = substr(s, RSTART, 2)
        a = trim(substr(s, 1, RSTART - 1)); s = trim(substr(s, RSTART + 2))
        gsub(/"/, "", a); gsub(/"/, "", s)
        return op == "==" ? a == s : a != s
    }
    gsub(/"/, "", s)
    return s != "" && s != "0" && s !~ /^\$\(/
}
function cond(s,    n, i, j, m, a, b, v) {
    if (xp) return xcond(s)
    s = expand(s)
    gsub(/\$\([A-Za-z0-9_]+\)/, "", s)
    n = split(s, a, /\|\|/)
    for (i = 1; i <= n; i++) {
        v = 1
        m = split(a[i], b, /&&/)
        for (j = 1; j <= m; j++) if (!term(b[j])) v = 0
        if (v) return 1
    }
    return 0
}
function dirof(f) { sub(/\/[^\/]*$/, "", f); return f }
# An included file: from the directory of the including file, then from those of the
# files including it; one of the NT tree ($(BASEDIR), $(_NTROOT) or $(_NTBINDIR), as
# incdirs.sh: the SFM makefiles UI=$(_NTBINDIR)\private\net\ui) from /work; another
# undefined macro leaves it unresolved.
function locate(p,    i, cmd, r) {
    gsub(/\\/, "/", p); gsub(/["<>]/, "", p)
    if (xp) return xlocate(p)
    sub(/^\$\((BASEDIR|_NTROOT|_NTBINDIR)\)/, "/work", p)
    if (p ~ /\$/) return ""
    for (i = nest; i >= 1; i--) {
        cmd = "bash \"" self "\" --resolve \"" dirs[i] "\" \"" p "\""
        r = ""; cmd | getline r; close(cmd)
        if (r != "") return r
    }
    return ""
}
# In the XP tree: an absolute path; a path from . or .. from the directory nmake runs in (that of
# the component: the .\sources. of makefile.def, ..\$(TARGET_DIRECTORY)\sources.); a name from the
# directory of the including file, then those of the files including it, then that of the component.
# The version of the port of each is taken first (srcmacro.sh --resolve-port).
function xlocate(p,    i) {
    # (one named from the root of the tree, $(_NTROOT)\ds\project.mk of ds\ese98\src\project.mk: \nt)
    if (p ~ /^\/[Nn][Tt]\//) p = "/work" p
    if (p ~ /^\//) return xres("", p)
    if (p ~ /^\.\.?\//) return xres(cwd, p)
    for (i = nest; i >= 1; i--) if (xres(dirs[i], p) != "") return xfound
    return xres(cwd, p)
}
# (the directory of a file found, xdir, is that of the tree it stands for, also for the version
# of the port: the includes of the makefile.plt of the port are those of the tools of the tree)
function xnorm(p,    n, a, i, o, k) {
    n = split(p, a, "/"); k = 0
    for (i = 1; i <= n; i++) { if (a[i] == "" || a[i] == ".") continue; if (a[i] == "..") { if (k) k--; continue } o[++k] = a[i] }
    p = ""; for (i = 1; i <= k; i++) p = p "/" o[i]
    return p
}
function xres(d, p,    cmd, r) {
    cmd = "bash \"" self "\" --resolve-port \"" (d == "" ? "/" : d) "\" \"" p "\""
    r = ""; cmd | getline r; close(cmd)
    xfound = r; xdir = dirof(xnorm((p ~ /^\// ? "" : d "/") p))
    return r
}
function include(f, d,    line) {
    dirs[++nest] = d != "" ? d : dirof(f)
    while ((getline line < f) > 0) take(line)
    close(f)
    # (a definition continued to the end of the file ends there: RSHELL\SERVER UMLIBS)
    if (cont != "") { line = cont; cont = ""; take(line) }
    nest--
}
# Directives are taken where they stand, also inside a definition continued over
# lines; the lines of a branch not taken are skipped.
function take(line,    d, w, rest, c, more, n, v, f, old, out, i) {
    gsub(/[\r\032]/, "", line)
    # (a directive continued over lines, the !if of ole32\ole.inc that gives _OLE32_: joined first)
    if (dcont != "") { line = dcont " " line; dcont = "" }
    if (line ~ /^[ \t]*!/ && line ~ /\\[ \t]*$/) { sub(/\\[ \t]*$/, "", line); dcont = line; return }
    if (line ~ /^[ \t]*!/) {
        d = line; sub(/^[ \t]*![ \t]*/, "", d)
        w = toupper(d); sub(/[ \t(].*/, "", w)
        rest = d; sub(/^[A-Za-z]+[ \t]*/, "", rest)
        # (a comment after the name: "!ifdef NTMAKEENV    # Prevent ...", the makefiles of shell\lib)
        if (w == "IFDEF" || w == "IFNDEF") sub(/[ \t]*#.*/, "", rest)
        if (w == "IF" || w == "IFDEF" || w == "IFNDEF") {
            c = w == "IF" ? cond(rest) : (w == "IFDEF" ? (trim(rest) in mac) : !(trim(rest) in mac))
            depth++; taken[depth] = c; on[depth] = on[depth - 1] && c
        } else if (w == "ELSEIF") {
            c = !taken[depth] && cond(rest)
            if (c) taken[depth] = 1
            on[depth] = on[depth - 1] && c
        } else if (w == "ELSE" && toupper(rest) ~ /^IF(N?DEF)?([ \t(]|$)/) {
            # (!ELSE IF, !ELSE IFDEF, !ELSE IFNDEF: an !ELSEIF)
            w = toupper(rest); sub(/[ \t(].*/, "", w); rest = substr(rest, length(w) + 1)
            c = w == "IF" ? cond(rest) : (w == "IFDEF" ? (trim(rest) in mac) : !(trim(rest) in mac))
            c = !taken[depth] && c
            if (c) taken[depth] = 1
            on[depth] = on[depth - 1] && c
        } else if (w == "ELSE") {
            on[depth] = on[depth - 1] && !taken[depth]; taken[depth] = 1
        } else if (w == "ENDIF") {
            depth--
        } else if (on[depth] && w == "UNDEF") {
            delete mac[trim(rest)]
        } else if (on[depth] && w == "INCLUDE") {
            f = trim(expand(rest))
            if (xp) { if ((f = locate(f)) != "") include(f, xdir) }
            else if (tolower(f) ~ /makefile\.def$/) { if (!sources++) { include(port, dirof(src)); mfc() } }
            else if ((f = locate(f)) != "") include(f)
        }
        return
    }
    if (!on[depth]) return
    # a comment line, also one inside a definition continued over lines (nmake drops it
    # and the definition goes on)
    if (line ~ /^[ \t]*#/) return
    # (and a comment at the end of a line, which nmake drops too: C_DEFINES=... -DNot_VxD # -DPROFILEREMIXING
    # of DirectSound; ^# is a # kept)
    if (index(line, "#")) { gsub(/\^#/, "\001", line); sub(/[ \t]*#.*/, "", line); gsub(/\001/, "#", line) }
    more = sub(/\\[ \t]*$/, "", line)
    if (cont != "") line = cont " " line
    if (more) { cont = line; return }
    cont = ""
    # (XP: a name may start with a digit, 386=0; a rule, x: y, or a command is no definition)
    if (xp) { if (line !~ /^[A-Za-z0-9_]+[ \t]*=/) return }
    else if (line !~ /^[A-Za-z_][A-Za-z0-9_]*[ \t]*=/) return
    n = line; sub(/[ \t]*=.*/, "", n)
    v = line; sub(/^[^=]*=[ \t]*/, "", v)
    # (XP: kept as defined, to be expanded when used; a definition that names itself, X=$(X) y, takes
    # the old value of X there, as nmake does, and keeps its other macros to be expanded when used:
    # C_DEFINES=$(C_DEFINES) $(DEFINE_SYSTEM_COMPATIBLE_ASSEMBLY_NAME), which makefile.def defines
    # after the SOURCES; $(X:a=b) of itself is expanded at once)
    if (xp && index(v, "$(" n ")") == 0 && index(v, "$(" n ":") == 0) { mac[n] = trim(v); return }
    if (xp && index(v, "$(" n ":") == 0) {
        old = (n in mac) ? mac[n] : ""; out = ""
        while ((i = index(v, "$(" n ")")) > 0) { out = out substr(v, 1, i - 1) old; v = substr(v, i + length(n) + 3) }
        mac[n] = trim(out v); return
    }
    v = trim(expand(v)); mac[n] = v
}
# makefile.def after the SOURCES of a component of MFC (USE_MFC, USE_MFCUNICODE): the entry, run-time
# DLL and native exceptions (MFC 4) it gives one by default, MFC_FLAGS, MFC_INCLUDES and MFC_LIBS (MFC 4:
# the static part of the DLL first), and the symbol of that part the link includes
function mfc(    u, s, v, d, l) {
    if (!("USE_MFC" in mac) && !("USE_MFCUNICODE" in mac)) return
    u = ("USE_MFCUNICODE" in mac) ? "u" : ""; s = "USE_STATIC_MFC" in mac
    if (!("UMENTRY" in mac)) mac["UMENTRY"] = (u != "" && !("USE_MFC30" in mac)) ? "wwinmain" : "winmain"
    if (mac["TARGETTYPE"] == "DYNLINK" && !("DLLENTRY" in mac)) mac["DLLENTRY"] = "_DllMainCRTStartup"
    if (!("UMTYPE" in mac)) mac["UMTYPE"] = "windows"
    if (!("USE_MSVCRT" in mac) && !("USE_NOLIBS" in mac) && !("USE_MSVCRT40" in mac) && !("USE_MSVCRT20" in mac))
        mac[s ? "USE_LIBCMT" : "USE_CRTDLL"] = "1"
    v = trim(mac["MFC_FLAGS"] " -D_AFX_NOFORCE_LIBS")
    if (u != "") v = v " -DUNICODE -D_UNICODE"
    l = "$(BASEDIR)\\public\\sdk\\lib\\*\\"
    if ("USE_MFC30" in mac) {
        v = v " -D_AFXDLL -DNDEBUG"
        d = "$(BASEDIR)\\public\\sdk\\inc\\mfc30"
        if (!("MFC_LIBS" in mac)) mac["MFC_LIBS"] = l "cfm30" u ".lib " l "cfmo30" u ".lib"
    } else {
        if (!s) {
            v = v " -D_AFXDLL"; mac["LINKER_FLAGS"] = trim(mac["LINKER_FLAGS"] " /include:__afxForceSTDAFX")
            if ("MFC_USRDLL" in mac) { v = v " -D_USRDLL"; mac["LINKER_FLAGS"] = mac["LINKER_FLAGS"] " /include:__afxForceUSRDLL" }
        }
        mac["USE_NATIVE_EH"] = "1"
        mac["USE_RTTI"] = "1"
        if (u != "" && mac["UMENTRY"] == "winmain") mac["UMENTRY"] = "wwinmain"
        else if (u != "" && mac["UMENTRY"] == "main") mac["UMENTRY"] = "wmain"
        if (!("MFC_VER" in mac)) mac["MFC_VER"] = "42"
        d = "$(BASEDIR)\\public\\sdk\\inc\\mfc" mac["MFC_VER"]
        if (!("MFC_LIBS" in mac) && s) mac["MFC_LIBS"] = l (u != "" ? "u" : "n") "afxcw.lib"
        else if (!("MFC_LIBS" in mac)) {
            mac["MFC_STATIC_LIB"] = l "mfcs" mac["MFC_VER"] u ".lib"
            mac["MFC_LIBS"] = mac["MFC_STATIC_LIB"] " " l "mfc" mac["MFC_VER"] u ".lib"
        }
    }
    if (!("MFC_INCLUDES" in mac)) mac["MFC_INCLUDES"] = ("MFC_LANGUAGE" in mac) ? d "\\l." mac["MFC_LANGUAGE"] ";" d : d
    mac["MFC_FLAGS"] = v
}
BEGIN {
    depth = 0; on[0] = 1; nest = 0; sources = 0; cwd = dirof(src)
    mac["NTMAKEENV"] = "\\nt\\public\\oak\\bin"; mac["FREEBUILD"] = "1"
    # (the system a sample of the DDK is built for, as the build environment of the DDK sets it: the makefile of
    # drivers\ddk\wdmaudio\ac97\driver includes makefile.def only where it is defined and not "Win2K")
    mac["DDK_TARGET_OS"] = "WinXP"
    # (the XP tree: its BASEDIR, makefile.def in its tools, an ARM build)
    if (xp) { mac["BASEDIR"] = "/work/nt"; mac["_NTROOT"] = "\\nt"; mac["NTMAKEENV"] = "/work/nt/tools"; if (ENVIRON["A"] == "arm64") { mac["ARM64"] = "1"; mac["TARGETCPU"] = "ARM64" } else if (ENVIRON["A"] == "i386") { mac["386"] = "1"; mac["TARGETCPU"] = "I386" } else if (ENVIRON["A"] == "arm" || ENVIRON["A"] == "") { mac["ARM"] = "1"; mac["ARM32"] = "1"; mac["TARGETCPU"] = "ARM" } else { mac[toupper(ENVIRON["A"])] = "1"; mac["TARGETCPU"] = toupper(ENVIRON["A"]) } }
    # (the name of who builds, which razzle sets and ndis.sys keeps as text: -DBUILT_BY=$(_NTUSER))
    mac["_NTUSER"] = "pixp"
    # (and OS, of the environment of NT: the makefiles of DirectPlay include makefile.def only !if "$(OS)" == "Windows_NT")
    mac["OS"] = "Windows_NT"
    # (the root of the enlistment, as razzle sets it: $(SDXROOT)\public\internal\ds\inc in net\config\netman\conman)
    if (xp) mac["SDXROOT"] = "/work/nt"
    # (and the product and the kind of the build, as tools\ntenv.cmd and razzle set them: BUILD_PRODUCT=NT, of which
    # enduser\speech\common\common.inc builds SAPI with the static ATL 3.0, and a free build)
    if (xp) { mac["BUILD_PRODUCT"] = "NT"; mac["BUILD_PRODUCT_VER"] = "500"; mac["_BUILDTYPE"] = "fre" }
    n = split(ENVIRON["SRCMACROS"], pre, " ")
    for (i = 1; i <= n; i++) if ((j = index(pre[i], "=")) > 1) mac[substr(pre[i], 1, j - 1)] = substr(pre[i], j + 1)
    if (mk != "") include(mk, dirof(src))
    # (XP: a component of the port alone, of no makefile: makefile.def itself)
    if (xp && mk == "") { depth = 0; f = locate(mac["NTMAKEENV"] "/makefile.def"); if (f != "") include(f) }
    else if (!xp && !sources) { depth = 0; include(port, dirof(src)); mfc() }
    if (k == "*") for (n in mac) print n "=" (xp ? expand(mac[n]) : mac[n])
    else print (k in mac) ? (xp ? expand(mac[k]) : mac[k]) : ""
}' | tr -s ' \t' ' '
