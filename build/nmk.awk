# Translate one target's recipe in an NT makefil0 into shell for mkfarm.sh and
# the MIDL pass (tools/midl/gen-midl.sh):
#   NMK_TARGET='inc\ntddk.h' awk -f nmk.awk makefil0
# Supports what the recipes use: macros (also NAME=value lines in NMK_MACROS;
# undefined ones are empty, as in nmake; $(NAME:a=b) substitutes; $O, a name of one letter), conditionals (!IF
# with || && ! and parentheses, !IFDEF, !IFNDEF, !ELSEIF, !ELSE, !ENDIF), continued command lines,
# "type << > f" and "type << >> f" inline files (ended by <<, <<KEEP or <<NOKEEP),
# "type a > b", "type a >> b", cd, hextract, hsplit, munge, "wcshdr < a > b" and "ws2hdr < a" (also in a
# pipe, without the redirection), midl, mc, copy and cp (also "copy a + b c"),
# del/erase, md/mkdir, delnode, attrib (nothing), lib (also link -lib), rcpp, solidpp, binplace, link32 -dump, uixport, guidlib, kbdtool, prodfilt, xdosnet, mibcc and mkmsg, piped with "|", "mapmsg ... > f", "listmung list template > f", "riscdef ... > f",
# the generators (set, "nmake obj\x.obj", link with an inline response file, "obj\machine\x.exe args")
# ($@ and $** or $(**) as the target and its dependents, $? too, $(@D) $(@B) $(@F) $(@R) the parts of
# the target's name, also in inline files and as $$(@D) in a dependency line), echo ignored but into a file, inference rules
# (.FROM.TO, {FROMDIR}.FROM{TODIR}.TO: $<, $** and $? the source, $* its base), comment lines
# in recipes, "IF EXIST f cmd" with commands joined by "&" and the - prefix. Paths come out with "/" and the
# macros NMK_KEEP names (default SDKINC NTOSINC OAKINC BASEDIR) left as prefixes
# for the caller to resolve. With NMK_DEPS set it prints the target's dependents
# instead; with NMK_RULE set, the targets of its rule (exit status 1: it has none).

# s with each f replaced by t ($(NAME:f=t)).
function subst(s, f, t,    out, i) {
    if (f == "")
        return s
    out = ""
    while ((i = index(s, f)) > 0) {
        out = out substr(s, 1, i - 1) t
        s = substr(s, i + length(f))
    }
    return out s
}

# s with the file name macros of target t ($@, $(@D) its directory, $(@B) its base name, $(@F)
# its file name, $(@R) it without its extension), with pre before each: $ in a dependency line,
# where nmake reads $$@ and $$(@D) as the target's (its dynamic dependents).
function tnames(s, t, pre,    d, f, b, ref, i) {
    if (match(t, /.*[\/\\]/)) { d = substr(t, 1, RLENGTH - 1); f = substr(t, RLENGTH + 1) } else { d = "."; f = t }
    b = f; sub(/\.[^.]*$/, "", b)
    s = subst(s, pre "$(@D)", d); s = subst(s, pre "$(@B)", b); s = subst(s, pre "$(@F)", f)
    s = subst(s, pre "$(@R)", substr(t, 1, length(t) - length(f)) b)
    # ($*, the target without its extension, where it is not the $** of the dependents: $*.cln of the
    # rule of shell\makefile.inc)
    if (pre == "") while (match(s, /\$\*([^*]|$)/)) s = substr(s, 1, RSTART - 1) substr(t, 1, length(t) - length(f)) b substr(s, RSTART + 2)
    # (the target with a substitution, $(@:.h=_c.c): the stub MIDL writes beside the header it is asked for)
    while (match(s, /\$\(@:[^=)]*=[^)]*\)/)) {
        ref = substr(s, RSTART + 4, RLENGTH - 5); i = index(ref, "=")
        s = substr(s, 1, RSTART - 1) subst(t, substr(ref, 1, i - 1), substr(ref, i + 1)) substr(s, RSTART + RLENGTH)
    }
    return subst(s, pre "$@", t)
}

# The value of macro name.
function expandm(name,    v) {
    busy[name] = 1; v = expand(mac[name]); busy[name] = 0
    return v
}

# A definition v of macro name as nmake reads it: where it names itself ($(NAME) or
# $(NAME:a=b)), the earlier value e (INCLUDES=$(SDKINC);$(INCLUDES) of OLE's async docfile).
function selfref(v, name, e,    out, ref, val, i, st, ln) {
    out = ""
    while (match(v, "\\$\\(" name "(:[^)=]*=[^)]*)?\\)")) {
        st = RSTART; ln = RLENGTH
        ref = substr(v, st + 2, ln - 3); val = e
        # (with a substitution, in the earlier value as nmake has it, its macros expanded: the flags of the
        # compiler rewritten step by step, WOW64_COMPILER_FLAGS=$(WOW64_COMPILER_FLAGS:_IA64_=_X86_) of
        # base\\wow64\\cgen, whose first value names the macro that has the text to replace)
        if ((i = index(ref, ":")) > 0) { ref = substr(ref, i + 1); i = index(ref, "="); val = subst(expand(val), substr(ref, 1, i - 1), substr(ref, i + 1)) }
        out = out substr(v, 1, st - 1) val
        v = substr(v, st + ln)
    }
    return out v
}

function expand(s,    name, val, out, st, ln, sb, i) {
    out = ""
    while (match(s, /\$(\$|\([A-Za-z0-9_]+(:[^)=]*=[^)]*)?\)|[A-Za-z0-9_])/)) {
        st = RSTART; ln = RLENGTH
        # ($$, a dollar, is kept)
        if (substr(s, st + 1, 1) == "$") { out = out substr(s, 1, st + 1); s = substr(s, st + 2); continue }
        # (a name of one letter: $O)
        name = ln == 2 ? substr(s, st + 1, 1) : substr(s, st + 2, ln - 3); sb = ""
        if ((i = index(name, ":")) > 0) { sb = substr(name, i + 1); name = substr(name, 1, i - 1) }
        if (!rawtext && index(" " keep " ", " " name " "))
            val = name
        else
            val = (name in mac) && !busy[name] ? expandm(name) : ""
        if (sb != "") { i = index(sb, "="); val = subst(val, substr(sb, 1, i - 1), substr(sb, i + 1)) }
        out = out substr(s, 1, st - 1) val
        s = substr(s, st + ln)
    }
    out = out s
    if (!rawtext)
        gsub(/\\/, "/", out)
    return out
}

# A line of an inline file, as nmake writes it: its macros expanded, its backslashes kept.
function text(s,    v) {
    rawtext = 1; v = expand(s); rawtext = 0
    return v
}

# The position of the colon that ends the targets of a rule line s (0: none), outside the macro
# references: a substitution has its own ($(TARGETSOURCEFILES:kbd=..\tmp\kbd): of ntuser\kbd).
function colon(s,    i, c, depth) {
    depth = 0
    for (i = 1; i <= length(s); i++) {
        c = substr(s, i, 1)
        if (c == "(") depth++
        else if (c == ")") depth--
        else if (c == ":" && depth == 0) return i
    }
    return 0
}

# The head names the target: as its whole list of targets, or as one of them.
function names(h, t,    w, n, i) {
    # (a name of a directory either way: server\elf_s.c of a rule, server/elf_s.c among dependents)
    gsub(/\\/, "/", h); gsub(/\\/, "/", t)
    # (in any case, as nmake takes the names of files: CommonControls_i.c of a rule, commoncontrols_i.c of SOURCES)
    h = tolower(h); t = tolower(t)
    if (h == t)
        return 1
    if (t ~ /[ \t]/)
        return 0
    n = split(h, w, /[ \t]+/)
    for (i = 1; i <= n; i++)
        if (w[i] == t)
            return 1
    return 0
}

# The line that ends an inline file: <<, or <<KEEP and <<NOKEEP (whether nmake keeps the file).
function endinl(l) {
    return toupper(l) ~ /^<<[ \t]*((NO)?KEEP)?[ \t]*$/
}

# The inline files a command line opens: each of its <<, the blocks after it in turn (<<NAME too:
# the name nmake would give the file is not kept, each is a file of the scratch directory of the
# caller, nmk.inl1, nmk.inl2..., as nmake writes them to temporary files). The command, with the
# names of its files in place of the <<, runs once they are written: "cl @<< /Tc $< | pdlparse <<"
# of .pdl.hdl of inetcore\mshtml\types, a response file for each tool.
function ninl(l,    c) { c = l; return gsub(/<</, "", c) }
function inlfile(i) { return "${W:-/tmp}/nmk.inl" i }
function inlnames(l,    i, out) {
    out = ""; i = 0
    while (match(l, /<<[^ \t|<>&]*/)) { out = out substr(l, 1, RSTART - 1) inlfile(++i); l = substr(l, RSTART + RLENGTH) }
    return out l
}
# A line of an inline file that ends inside a substitution of a macro, $(CPPXX: =, whose text goes on
# in the next line: one macro reference, the line end in it ($(CPPXX: =<line end>) puts each of the
# flags of the preprocessor on a line of its own).
function openmac(l) { return l ~ /\$\([A-Za-z0-9_]+:[^)]*$/ }

# The commands out of recipe line l, which end the recipe when they fail, as nmake stops at a command
# that fails (set -e would not where the recipe runs in a test: the target of nttarget.sh), but
# with the - prefix, whose exit status nmake ignores (-del x, @-x); fails(l) for a command of an
# inline file.
function ign(l, out) {
    return l ~ /^@?-/ ? "{ " out "; } || true" : out fails(l)
}
function fails(l) {
    return l ~ /^@?-/ ? " || true" : " || exit 1"
}

# One command of a recipe, of those that "&" joins; a pipeline, each of its commands.
function command(cmd,    a, n, f, i) {
    sub(/^[ \t@-]+/, "", cmd)
    sub(/[ \t]+$/, "", cmd)
    gsub(/[ \t]*[12]?>[ \t]*[Nn][Uu][Ll]( 2>&1)?/, "", cmd)
    # (a blank on one side of the | is enough: "qgrep -v ??_E |uixport" of admin\netui\common\src\dll3)
    if (cmd ~ /[ \t]\|[^|]|[^|]\|[ \t]/) {
        n = split(cmd, a, /[ \t]+\|[ \t]*|[ \t]*\|[ \t]+/)
        f = command(a[1])
        for (i = 2; i <= n; i++) f = f " | " command(a[i])
        return f
    }
    # the filters wcshdr and ws2hdr: their input and output ("-" in a pipe)
    # (also named with .exe: wcshdr.exe < tmp.x > dinput.rc of DirectInput)
    if (cmd ~ /^(wcshdr|ws2hdr)(\.exe)?([ \t<>]|$)/) {
        a[1] = substr(cmd, 1, 6); a[2] = a[3] = "-"; sub(/^......(\.exe)?/, "", cmd)
        if (match(cmd, /<[ \t]*[^ \t<>|]+/)) { a[2] = substr(cmd, RSTART + 1, RLENGTH - 1); sub(/^[ \t]+/, "", a[2]) }
        if (match(cmd, />[ \t]*[^ \t<>|]+/)) { a[3] = substr(cmd, RSTART + 1, RLENGTH - 1); sub(/^[ \t]+/, "", a[3]) }
        return "nmk_" a[1] " " a[2] " " a[3]
    }
    # copy: its /a, /b and /v (verify) switches dropped, and "a+b" spaced as "a + b"
    if (tolower(cmd) ~ /^copy[ \t]/) {
        # (a binary copy, /b: the files whole; without it, as text, each up to its first Ctrl-Z. msiall.res of
        # admin\darwin\src\res, of msi.res and the others, has 0x1a in its bitmaps)
        copybin = (cmd ~ /[ \t]\/[Bb]([ \t]|$)/)
        gsub(/[ \t]+\/[AaBbVv]([ \t]|$)/, " ", cmd)
        gsub(/[ \t]*\+[ \t]*/, " + ", cmd)
        sub(/[ \t]+$/, "", cmd)
    }
    n = split(cmd, a, /[ \t]+/)
    if (tolower(a[1]) == "if" && tolower(a[2]) == "exist") {
        f = a[3]
        sub(/^[ \t]*[^ \t]+[ \t]+[^ \t]+[ \t]+[^ \t]+[ \t]*/, "", cmd)
        return "if nmk_exists " f "; then " command(cmd) "; fi"
    }
    if (tolower(a[1]) == "if" && tolower(a[2]) == "not" && tolower(a[3]) == "exist") {
        f = a[4]
        sub(/^[ \t]*[^ \t]+[ \t]+[^ \t]+[ \t]+[^ \t]+[ \t]+[^ \t]+[ \t]*/, "", cmd)
        return "if ! nmk_exists " f "; then " command(cmd) "; fi"
    }
    if (tolower(a[1]) == "copy" && a[3] == "+") {
        f = ""
        for (i = 2; i < n; i++) if (a[i] != "+") f = f " " a[i]
        return "nmk_copycat " (copybin ? "-b " : "") a[n] f
    }
    # (a publish, "$(PUBLISH_CMD) {file=place;place}": the file to each place; the command itself is
    # empty outside the build lab, which leaves the braces alone: setup_browser.c of browser\common)
    # (several in one command: {netdfs.h=...} {netdfs_s.c=...} of dfs\makefil0)
    if (cmd ~ /^[^ \t{]*([ \t]*\{[^=}]+=[^}]+\})+[ \t]*$/) {
        f = cmd; sub(/^[^{]*\{/, "", f); sub(/\}[ \t]*$/, "", f)
        n = split(f, a, /\}[ \t]*\{/)
        cmd = ""
        for (i = 1; i <= n; i++) {
            f = a[i]; gsub(/;/, " ", f); sub(/=/, " ", f)
            cmd = cmd (i > 1 ? " && " : "") "nmk_publish " f
        }
        return cmd
    }
    if (tolower(a[1]) == "copy" || a[1] == "cp")
        return "nmk_copy " a[2] " " (n > 2 ? a[3] : ".")
    # attrib: the file attributes (the archive bit) do not matter here
    if (tolower(a[1]) == "attrib")
        return ":"
    if (tolower(a[1]) == "del" || tolower(a[1]) == "erase")
        return "nmk_del " substr(cmd, length(a[1]) + 2)
    if (tolower(a[1]) == "rename" || tolower(a[1]) == "ren")
        return "nmk_rename " a[2] " " a[3]
    if (tolower(a[1]) == "move")
        return "nmk_move " a[2] " " a[3]
    if (tolower(a[1]) == "md" || tolower(a[1]) == "mkdir")
        return "nmk_md " substr(cmd, length(a[1]) + 2)
    if (tolower(a[1]) == "delnode") {
        sub(/^[^ \t]+[ \t]+([-\/][Qq][ \t]+)?/, "", cmd)
        return "nmk_delnode " cmd
    }
    if (tolower(a[1]) == "lib")
        return "nmk_lib " substr(cmd, 5)
    if (tolower(a[1]) == "link" && tolower(a[2]) ~ /^[-\/]lib$/) {
        sub(/^[^ \t]+[ \t]+[^ \t]+[ \t]*/, "", cmd)
        return "nmk_lib " cmd
    }
    if (tolower(a[1]) == "mc")
        return "nmk_mc " substr(cmd, 4)
    if (tolower(a[1]) == "rc" || tolower(a[1]) == "rc.exe")
        return "nmk_rc " substr(cmd, length(a[1]) + 2)
    # (an include list -I.;..\inc is one argument: ; is no command separator for nmake)
    if (a[1] == "midl" || tolower(a[1]) == "midl.exe") {
        cmd = substr(cmd, length(a[1]) + 2); gsub(/;/, "\\;", cmd)
        return "nmk_midl " cmd
    }
    if (a[1] == "hextract")
        return "nmk_hextract " substr(cmd, 10)
    # (shfusion2.bat of the tools of the tree, a Perl script: the isolation aware stubs of a header)
    # (cleaninf, which takes the comments out of an INF: the INF as it is)
    if (tolower(a[1]) ~ /^cleaninf(\.exe)?$/)
        return "nmk_cleaninf " substr(cmd, length(a[1]) + 2)
    # (a Perl script of the tree, its files read as on Windows: splthdr.pl of inetcore\published\inc,
    # dlg.pl of shdocvw)
    # (also by the path of the copy a component keeps: $(UTILDIR)\perl of multimedia\danim\makefil0)
    if (tolower(a[1]) ~ /(^|\/)perl(\.exe)?$/)
        return "PERLIO=:crlf perl " substr(cmd, length(a[1]) + 2)
    if (a[1] == "shfusion2") {
        # (an option of the script after the redirection, SetStubsFile('file') of winbase.h: one word
        # to the shell)
        cmd = substr(cmd, 11)
        gsub(/[A-Za-z_]+\('[^']*'\)/, "\"&\"", cmd)
        return "nmk_shfusion2 " cmd
    }
    if (a[1] == "hsplit")
        return "nmk_hsplit " substr(cmd, 8)
    if (tolower(a[1]) ~ /\.bat$/)
        return "nmk_bat " cmd
    if (tolower(a[1]) == "cd")
        return "cd " a[2]
    # (touch, of the tools of the tree: the time of a file copied, esentprf.ini of ESE)
    if (tolower(a[1]) == "touch")
        return "touch " substr(cmd, 7)
    if (tolower(a[1]) == "munge")
        return "nmk_munge " substr(cmd, 7)
    # (type with its redirection written against the file, "type a >>b": as "type a >> b")
    if (a[1] == "type" && n == 3 && a[3] ~ /^>/) {
        if (a[3] ~ /^>>./) return "nmk_cat " a[2] " " substr(a[3], 3)
        if (a[3] ~ /^>[^>]/) return "nmk_type " a[2] " " substr(a[3], 2)
    }
    # (type of a file alone: on the output, a message, or the input of a pipe)
    if (a[1] == "type" && n == 2)
        return "cat " a[2]
    # (call of a batch file of the component: comphtml of inetcore\mshtml\types, which compares the files
    # it made with those published in the tree, and says when they differ)
    if (tolower(a[1]) == "call" && n > 1) {
        sub(/^[^ \t]+[ \t]+/, "", cmd)
        return command(cmd)
    }
    if (tolower(a[1]) ~ /^comphtml(\.bat)?$/)
        return "nmk_comphtml " substr(cmd, length(a[1]) + 2)
    # (the build tools of Trident, inetcore\mshtml\btools, by the path of their x86 programs: the host
    # tools, build/make-xptridenttools.sh)
    if (tolower(a[1]) ~ /(^|\/)(pdlparse|ascparse|nfparse)\.exe$/) {
        f = tolower(a[1]); sub(/^.*\//, "", f); sub(/\.exe$/, "", f)
        return "nmk_btool " f " " substr(cmd, length(a[1]) + 2)
    }
    # (mofcomp of WMI, the .mof files of its components split into their neutral part and the localized
    # .mfl (-amendment): XP's own, a host tool of make-xplib.sh (HOSTIMG) with mofd.dll beside it)
    if (tolower(a[1]) ~ /^mofcomp(\.exe)?$/)
        return "nmk_btool mofcomp " substr(cmd, length(a[1]) + 2)
    # (wmimofck of WMI, base\wmi\mofcheck: the header of a driver's WMI data out of its binary MOF, "wmimofck
    # -hO\x.h O\x.bmf" of the makefile.inc of e100bex, rndismp and the WDM drivers. A host tool like mofcomp:
    # built in the 32-bit mirror (base/wmi/bmof/ansi, base/wmi/mofcheck) and copied to obj/host as WMIMOFCK.EXE)
    if (tolower(a[1]) ~ /^wmimofck(\.exe)?$/)
        return "nmk_btool wmimofck " substr(cmd, length(a[1]) + 2)
    # (the thunk tools of WOW64, base\wow64\tools: sortpp makes the database of the types and functions of
    # Windows' headers preprocessed as x86 (cgen), genthnk writes the thunks of a DLL out of it and a template
    # (whnt32, whbase, whcon, whwin32), gennt32t the 32-bit types (nt32.h), idlclean takes the MIDL attributes
    # out of the preprocessed text. Host tools like mofcomp: built in the 32-bit mirror with XP's own headers
    # (base/wow64/tools/*) and copied to obj/host; the redirection of gennt32t and ppm2pps kept for the shell)
    if (tolower(a[1]) ~ /^(sortpp|idlclean)(\.exe)?$/) {
        f = tolower(a[1]); sub(/\.exe$/, "", f)
        return "nmk_btool " f " " substr(cmd, length(a[1]) + 2)
    }
    if (tolower(a[1]) ~ /^genthnk(\.exe)?$/)
        return "nmk_genthnk " substr(cmd, length(a[1]) + 2)
    if (tolower(a[1]) ~ /^(gennt32t|ppm2pps)(\.exe)?$/) {
        f = tolower(a[1]); sub(/\.exe$/, "", f)
        cmd = substr(cmd, length(a[1]) + 2)
        sub(/[ \t]*>[ \t]*/, " \\> ", cmd)
        return "nmk_btoolout " f " " cmd
    }
    if (a[1] == "type" && a[3] == ">>")
        return "nmk_cat " a[2] " " a[4]
    if (a[1] == "type" && a[3] == ">")
        return "nmk_type " a[2] " " a[4]
    if (tolower(a[1]) == "mapmsg") {
        # (or >>: rasmsg.mc of RAS, of two headers)
        if (!sub(/[ \t]*>>[ \t]*/, " \\>\\> ", cmd))
            sub(/[ \t]*>[ \t]*/, " \\> ", cmd)
        return "nmk_mapmsg " substr(cmd, 8)
    }
    if (tolower(a[1]) == "listmung") {
        sub(/[ \t]*>[ \t]*/, " \\> ", cmd)
        return "nmk_listmung " substr(cmd, 10)
    }
    # (tok, the token merge utility of admin\darwin\tools, an x86 program alone: $(TOOLS_DIR)\tok -q -f rcv.tok rcv.src > msi.rcv)
    if (tolower(a[1]) ~ /(^|\/)tok(\.exe)?$/) {
        sub(/[ \t]*>[ \t]*/, " \\> ", cmd)
        return "nmk_tok " substr(cmd, length(a[1]) + 2)
    }
    # (m4 [-DNAME]... FILE > OUT, the macro processor of sdktools: mix.cpp of DirectSound)
    if (tolower(a[1]) ~ /^m4(\.exe)?$/) {
        sub(/[ \t]*>[ \t]*/, " \\> ", cmd)
        return "nmk_m4 " substr(cmd, length(a[1]) + 2)
    }
    if (tolower(a[1]) == "cl") {
        sub(/[ \t]*>[ \t]*/, " \\> ", cmd)
        return "nmk_cpp " substr(cmd, 4)
    }
    if (tolower(a[1]) == "riscdef") {
        sub(/[ \t]*>[ \t]*/, " \\> ", cmd)
        return "nmk_riscdef " substr(cmd, 9)
    }
    if (a[1] == "rcpp" || a[1] == "solidpp" || a[1] == "binplace" || a[1] == "link32" || a[1] == "uixport" || a[1] == "gensrv" || a[1] == "guidlib" || a[1] == "kbdtool" || a[1] == "prodfilt" || a[1] == "xdosnet" || a[1] == "mibcc" || a[1] == "generr")
        return "nmk_" cmd
    # (GIDL, the interface compiler of DirectUser, a tool the tree has as an x86 program only: tools/xpgidl.pl)
    if (tolower(a[1]) ~ /^gidl(\.exe)?$/)
        return "nmk_gidl " substr(cmd, length(a[1]) + 2)
    # mkmsg, by the directory of its build (vctools' $(MKMSG_DIR)\mkmsg)
    if (tolower(a[1]) ~ /(^|\/)mkmsg(\.exe)?$/)
        return "nmk_mkmsg " substr(cmd, length(a[1]) + 2)
    # a generator: the environment of nmake (set NAME=), the object nmake makes, its link and
    # the program the recipe made, run
    if (tolower(a[1]) == "set")
        return ":"
    if (tolower(a[1]) == "nmake")
        return "nmk_nmake " substr(cmd, 7)
    if (tolower(a[1]) == "link")
        return "nmk_link " substr(cmd, 6)
    # (qgrep, the grep of the tree, in a pipe: "link -dump -symbols $(**) | qgrep -v ??_G | uixport"
    # of admin\netui\common\src\dll3, the export list of a NET UI DLL)
    if (tolower(a[1]) ~ /^qgrep(\.exe)?$/) {
        # (each argument quoted: ??_G is a pattern of qgrep, no name of files for the shell)
        f = "nmk_qgrep"
        for (i = 2; i <= n; i++) f = f " \x27" a[i] "\x27"
        return f
    }
    if (tolower(a[1]) ~ /^obj\/[^\/]+\/[^\/]+\.exe$/)
        return "nmk_run " cmd
    return "echo \x27nmk: unsupported command: " cmd "\x27 >&2; exit 1"
}

# A directory of an inference rule ({..\}, {$O}; {} the current one), as the paths of targets are.
function ruledir(d) {
    d = expand(d); sub(/\/+$/, "", d)
    return d == "" ? "." : d
}

# The commands of an inference rule .FROM.TO or {FROMDIR}.FROM{TODIR}.TO for the target, $< (and
# $** and $?) its source, $* its base: the source of the base of a target in TODIR in FROMDIR (either
# directory the current one if not named), of a rule of no directories that of the target. Of several
# rules for the target, one whose source is there, as nmake looks for it (the three {DIR}.pdl{$O}.pdl
# of inetcore\mshtml\types, a copy of each of three directories).
function infer(    r, s, fe, te, fd, td, paths, ext, dir, base, src, i, l, k, j, jn, x, n, part, pass, junk) {
    ext = tgt; sub(/^.*\./, "", ext)
    dir = tgt; if (!sub(/\/[^\/]*$/, "", dir)) dir = "."
    for (pass = 1; pass <= 2; pass++) for (r in infn) {
        if (pass == 2 && ENVIRON["NMK_RULE"]) return 0
        s = r; fd = td = ""; paths = r ~ /[{]/
        if (substr(s, 1, 1) == "{") { fd = substr(s, 2, index(s, "}") - 2); s = substr(s, index(s, "}") + 1) }
        fe = te = substr(s, 2)
        if ((i = index(fe, "{")) > 0) {
            td = substr(fe, i + 1); fe = substr(fe, 1, i - 1)
            te = substr(td, index(td, "}") + 2); td = substr(td, 1, index(td, "}") - 1)
        } else { sub(/\..*/, "", fe); sub(/^[^.]*\./, "", te) }
        if (tolower(te) != tolower(ext) || paths && tolower(ruledir(td)) != tolower(dir))
            continue
        base = substr(tgt, 1, length(tgt) - length(ext) - 1)
        b = base; sub(/^.*\//, "", b)
        src = paths ? ruledir(fd) "/" b "." fe : base "." fe
        sub(/^\.\//, "", src)
        if (pass == 1) { if ((x = there(src)) == "") continue; src = x }
        # (NMK_RULE: the target has a rule, one of inference whose source is there: types.pdl of
        # inetcore\mshtml\types, a copy of that of src\core\types)
        if (ENVIRON["NMK_RULE"]) { print tgt; return 1 }
        if (ENVIRON["NMK_DEPS"]) { print src; return }
        s = substr(src, 1, length(src) - length(fe) - 1)
        for (i = 1; i <= infn[r]; i++) {
            l = infc[r, i]
            if (substr(l, 1, 1) == "\001") {
                l = substr(l, 2)
                print (endinl(l) ? "NMK_EOF" : text(infnames(l, base, b, src, s)))
                continue
            }
            l = expand(infnames(l, base, b, src, s)); sub(/^[ \t]+/, "", l)
            split(l, a, /[ \t]+/)
            if (a[1] == "type" && a[2] == "<<") {
                print (a[3] == ">" ? "nmk_new " : "nmk_add ") a[4] " <<'NMK_EOF'" fails(l)
                continue
            }
            # (a command with inline files: each written to its file, then the command, ninl)
            if ((k = ninl(l)) > 0) {
                for (j = 1; j <= k; j++) {
                    print "cat > " inlfile(j) " <<'NMK_EOF'"
                    jn = ""
                    while (++i <= infn[r]) {
                        x = substr(infc[r, i], 2)
                        if (jn != "") { x = jn "\n" x; jn = "" }
                        if (endinl(x)) break
                        if (openmac(x)) { jn = x; continue }
                        print text(infnames(x, base, b, src, s))
                    }
                    print "NMK_EOF"
                }
                n = split(inlnames(l), part, /[ \t]*&[ \t]*/)
                x = command(part[1])
                for (j = 2; j <= n; j++) x = x "; " command(part[j])
                print ign(l, x)
                continue
            }
            print ign(l, command(l))
        }
        return
    }
}

# A line of an inference rule with the names of its source and target in place ($< $* $@ and the
# parts of their names), base the target without its extension, b its base name, src the source,
# s it without its extension.
function infnames(l, base, b, src, s) {
    gsub(/\$\(\*R\)/, base, l); gsub(/\$\(\*B\)/, b, l)
    gsub(/\$\(<B\)/, b, l); gsub(/\$\(<F\)/, src, l); gsub(/\$\(@B\)/, b, l); gsub(/\$\(@F\)/, tgt, l)
    gsub(/\$\(<R\)/, s, l); gsub(/\$\(@R\)/, base, l)
    gsub(/\$\(\*\*\)/, src, l); gsub(/\$\*\*/, src, l)
    gsub(/\$</, src, l); gsub(/\$\?/, src, l); gsub(/\$\*/, base, l); gsub(/\$@/, tgt, l)
    return l
}

# The value of an !IF expression: terms joined by || and &&, each "a" == "b", "a" != "b",
# defined(NAME) or a number, in parentheses or negated by !.
function term(e,    l, r) {
    gsub(/^[ \t(]+|[ \t)]+$/, "", e)
    if (e ~ /^![^=]/)
        return !term(substr(e, 2))
    if (e ~ /"[^"]*"[ \t]*[!=]=[ \t]*"[^"]*"/) {
        l = e; sub(/^[^"]*"/, "", l); sub(/".*/, "", l)
        r = e; sub(/^.*[!=]=[ \t]*"/, "", r); sub(/".*/, "", r)
        return e ~ /!=/ ? l != r : l == r
    }
    if (match(e, /[Dd][Ee][Ff][Ii][Nn][Ee][Dd][ \t]*\([ \t]*[A-Za-z0-9_]+/)) {
        l = substr(e, RSTART, RLENGTH); sub(/^[^(]*\([ \t]*/, "", l)
        return l in mac
    }
    return e + 0 != 0
}
function cond(e,    n, i, j, m, a, b, v) {
    n = split(expand(e), a, /\|\|/)
    for (i = 1; i <= n; i++) {
        v = 1
        m = split(a[i], b, /&&/)
        for (j = 1; j <= m; j++) if (!term(b[j])) v = 0
        if (v) return 1
    }
    return 0
}

BEGIN {
    active = 1
    target = ENVIRON["NMK_TARGET"]
    tgt = target; gsub(/\\/, "/", tgt)
    keep = ENVIRON["NMK_KEEP"] ? ENVIRON["NMK_KEEP"] : "SDKINC NTOSINC OAKINC BASEDIR"
    n = split(ENVIRON["NMK_MACROS"], d, "\n")
    for (i = 1; i <= n; i++)
        if ((j = index(d[i], "=")) > 0)
            mac[substr(d[i], 1, j - 1)] = substr(d[i], j + 1)
}

{ sub(/\r$/, "") }

inline {
    if (inljoin != "") { $0 = inljoin "\n" $0; inljoin = "" }
    if (endinl($0)) {
        print "NMK_EOF"
        # (the next inline file of the command, or the command, once its files are written)
        if (inlleft > 1) { inlleft--; print "cat > " inlfile(++inlnum) " <<'NMK_EOF'"; next }
        if (inlcmd != "") print inlcmd
        inline = 0; inlleft = 0; inlcmd = ""
        next
    }
    if (openmac($0)) { inljoin = $0; next }
    print text(tnames($0, target, ""))
    next
}

# Conditionals (!IF, !IFDEF, !IFNDEF, !ELSEIF, !ELSE, !ENDIF): the lines of the branch taken.
/^![ \t]*([Ii][Ff]|[Ee][Ll][Ss][Ee]|[Ee][Nn][Dd][Ii][Ff])/ {
    dv = $0; sub(/^![ \t]*/, "", dv)
    kw = tolower(dv); sub(/[ \t].*/, "", kw)
    arg = dv; sub(/^[^ \t]*[ \t]*/, "", arg); sub(/[ \t]+$/, "", arg)
    if (kw == "if" || kw == "ifdef" || kw == "ifndef") {
        up[++depth] = active
        c = kw == "ifdef" ? (arg in mac) : kw == "ifndef" ? !(arg in mac) : cond(arg)
        taken[depth] = c; active = up[depth] && c
    } else if (kw == "elseif") {
        c = !taken[depth] && cond(arg); taken[depth] = taken[depth] || c; active = up[depth] && c
    } else if (kw == "else") {
        active = up[depth] && !taken[depth]; taken[depth] = 1
    } else if (kw == "endif") {
        active = up[depth--]
    }
    next
}
!active { next }

# The lines of an inline file (<<) of an inference rule, as they are (those of each of the inline
# files of its command: two of .pdl.hdl of inetcore\mshtml\types, the response file of the
# preprocessor and that of pdlparse).
infinline { infc[inf, ++infn[inf]] = "\001" $0; if (endinl($0)) infinline--; next }

# Comment lines, in and out of recipes.
/^#/ { next }

# The rule of the target is over at the next line that is no command. If it had none, the target
# takes an inference rule, which may come later in the file (shell\published\inc: the dependency
# lines of the .w files first, the rules that make headers of them at the end): the reading goes on.
# Or the commands of another rule of the same target, whose dependents add to those of this one, as
# nmake joins the dependency lines of a target: "$O\OptsHold.tlb : OptsHold.idl" of inetcore\mshtml\src\edit,
# then "$O\optshold.tlb : $O\optshold.idl" and its midl (prevdeps, the dependents so far).
inrecipe && !headcont && !ncmds && cmdcont == "" && /^[^ \t]/ { inrecipe = 0; prevdeps = deps }

# Inference rules (.FROM.TO:) and their commands, for a target without a rule of its own.
ininf && /^[ \t]+[^ \t]/ { infc[inf, ++infn[inf]] = $0; infinline = ninl($0); next }
ininf { ininf = 0 }
!inrecipe && /^([{][^}]*[}])?\.[A-Za-z0-9]+([{][^}]*[}])?\.[A-Za-z0-9]+[ \t]*:/ {
    inf = $0; sub(/[ \t]*:.*/, "", inf); infn[inf] = 0; ininf = 1
    next
}

# Macro definitions, with backslash continuation.
!inrecipe && cont != "" {
    line = $0; more = sub(/\\$/, "", line)
    mac[cont] = mac[cont] " " selfref(line, cont, earlier)
    if (!more) cont = ""
    next
}

!inrecipe && /^[A-Za-z_][A-Za-z0-9_]*[ \t]*=/ {
    name = $0; sub(/[ \t]*=.*/, "", name)
    val = $0; sub(/^[^=]*=[ \t]*/, "", val)
    more = sub(/\\$/, "", val)
    earlier = (name in mac) ? mac[name] : ""
    mac[name] = selfref(val, name, earlier)
    cont = more ? name : ""
    next
}

# The rule of the target (its dependents continued over lines ending in a backslash).
!inrecipe && !finished {
    c = colon($0)
    head = substr($0, 1, c - 1); sub(/[ \t]+$/, "", head)
    if (c && names(expand(head), expand(target))) {
        tgt = target; gsub(/\\/, "/", tgt)
        deps = substr($0, c + 1); sub(/^:?[ \t]*/, "", deps)
        headcont = sub(/\\[ \t]*$/, "", deps)
        if (prevdeps != "") deps = prevdeps " " deps
        inrecipe = 1
        matched = 1
        if (ENVIRON["NMK_RULE"]) { print expand(head); exit }
        next
    }
}

inrecipe && headcont {
    l = $0; headcont = sub(/\\[ \t]*$/, "", l); deps = deps " " l
    next
}

inrecipe && /^[^ \t]/ { exit }

# A command line, continued over lines ending in a backslash.
inrecipe && /^[ \t]+[^ \t]/ {
    # (NMK_DEPS: the dependents alone, of every rule of the target, said at the end)
    if (ENVIRON["NMK_DEPS"]) next
    line = $0
    if (sub(/\\[ \t]*$/, "", line)) { cmdcont = cmdcont line " "; next }
    l = cmdcont line; cmdcont = ""
    gsub(/\\/, "/", deps)
    # (! before the command: the command once for each dependent, $** and $? each in turn, as nmake
    # runs it: "!type $** >>$O\mshtmdid.h" of inetcore\mshtml\types)
    if (l ~ /^[ \t]*[@-]*!/) {
        sub(/!/, "", l)
        nd = split(expand(tnames(deps, tgt, "$")), dl, /[ \t]+/)
        for (di = 1; di <= nd; di++) if (dl[di] != "") { x = l; gsub(/\$\(\*\*\)|\$\*\*|\$\?/, dl[di], x); cmdline(x) }
        next
    }
    gsub(/\$\(\*\*\)/, deps, l)
    gsub(/\$\*\*/, deps, l)
    gsub(/\$\?/, deps, l)
    cmdline(l)
}

# One command line of the recipe of the target, its dependents in place.
function cmdline(l,    line, n, a, efile, etext, eop, out, part, i, pscr, pre) {
    # (the script of perl -e "..." is no path: its backslashes stay, and the shell gets it in single quotes, so
    # $_ is Perl's too. "s/\: public IDispatch/\: public CDispatch/g;print $_;" of iis\svcs\cmp\aspidl, which
    # came out as s//: public IDispatch//: ... and no asptlb.h, 2026-11-26)
    pscr = ""
    if (l ~ /^[ \t]*@?perl(\.exe)?[ \t]/ && match(l, /[ \t]-e[ \t]+"[^"]*"/)) {
        pscr = substr(l, RSTART, RLENGTH); pre = substr(l, 1, RSTART - 1); l = pre " -e NMK_PERL_SCRIPT" substr(l, RSTART + RLENGTH)
        sub(/^[ \t]-e[ \t]+"/, "", pscr); sub(/"$/, "", pscr); gsub(/\$\$/, "$", pscr); gsub(/\x27/, "\x27\\\x27\x27", pscr)
    }
    line = expand(tnames(l, tgt, ""))
    if (pscr != "") { i = index(line, "NMK_PERL_SCRIPT"); line = substr(line, 1, i - 1) "\x27" pscr "\x27" substr(line, i + 15) }
    gsub(/[ \t]*[12]?>[ \t]*[Nn][Uu][Ll]([ \t]*2>&1)?/, "", line)
    sub(/^[ \t]+/, "", line)
    # (a command of macros that are not defined is none: $(BINPLACE_CMD))
    if (line == "")
        return
    n = split(line, a, /[ \t]+/)
    if (a[1] == "type" && a[2] == "<<") {
        print (a[3] == ">" ? "nmk_new " : "nmk_add ") a[4] " <<'NMK_EOF'" fails(line)
        ncmds++
        inline = 1
        return
    }
    # echo: a message, but "echo text > file" and "echo text >> file" write the text, with the
    # blanks before the >, as a line of the file ("echo. > file" an empty one)
    if (a[1] ~ /^@?ech(o)?\.?$/) {
        if (match(line, />>?[ \t]*[^ \t>]+[ \t]*$/) && substr(line, RSTART - 1, 1) != "^") {
            efile = substr(line, RSTART); etext = substr(line, 1, RSTART - 1)
            eop = efile ~ /^>>/ ? "nmk_echo -a " : "nmk_echo -n "
            sub(/^>>?[ \t]*/, "", efile); sub(/[ \t]+$/, "", efile)
            if (!sub(/^@?ech(o)?\./, "", etext)) sub(/^@?ech(o)?[ \t]?/, "", etext)
            gsub(/\x27/, "\x27\\\x27\x27", etext)
            print eop efile " \x27" etext "\x27" fails(line)
            ncmds++
        }
        return
    }
    # a command with an inline file (link @<<, its response file): the file is its input, whose
    # arguments lib takes (nmk_lib @-)
    if (line ~ /@<<[ \t]*$/ && ninl(line) == 1) {
        sub(/[ \t]*@<<[ \t]*$/, "", line)
        out = command(line)
        print out (out ~ /^nmk_lib / ? " @-" : "") " <<'NMK_EOF'" fails(line)
        ncmds++
        inline = 1
        return
    }
    # any other with inline files: each written to its file, then the command (ninl)
    if (ninl(line) > 0) {
        n = split(inlnames(line), part, /[ \t]*&[ \t]*/)
        out = command(part[1])
        for (i = 2; i <= n; i++) out = out "; " command(part[i])
        inlcmd = ign(line, out); inlleft = ninl(line); inlnum = 1
        print "cat > " inlfile(1) " <<'NMK_EOF'"
        ncmds++
        inline = 1
        return
    }
    n = split(line, part, /[ \t]*&[ \t]*/)
    out = command(part[1])
    if (out ~ /^if nmk_exists/ && n > 1) {
        sub(/; fi$/, "", out)
        for (i = 2; i <= n; i++) out = out "; " command(part[i])
        out = out "; fi"
    } else
        for (i = 2; i <= n; i++) out = out "; " command(part[i])
    print ign(line, out)
    ncmds++
}

# A target without a rule, or whose rule has no commands, takes an inference rule.
END {
    if (ENVIRON["NMK_DEPS"] && matched) print expand(tnames(deps, tgt, "$"))
    if (ENVIRON["NMK_RULE"]) exit !(matched || infer())
    if (!matched || !ncmds) infer()
}

# The file p as the file system has it, its name in any case as NT finds it (baseDOM.pdl of the rules of
# inetcore\mshtml\types, basedom.pdl in the tree); "" when there is none.
function there(p,    d, f, n, c, x) {
    if ((getline c < p) >= 0) { close(p); return p }
    d = p; f = p
    if (!sub(/\/[^\/]*$/, "", d)) d = "."
    sub(/^.*\//, "", f)
    c = "ls -a \"" d "\" 2>/dev/null"; n = ""
    while ((c | getline x) > 0) if (tolower(x) == tolower(f)) n = (d == "." ? "" : d "/") x
    close(c)
    return n
}
