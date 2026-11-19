#!/usr/bin/perl
# What stands between a set of components of the XP tree and their build, found by reading them
# instead of building them: for each component named and every component whose library it links
# (and theirs), read from its sources file (build/srcmacro.sh) and its sources in the view:
#   - what it links and which component makes each library; a library nothing makes
#   - a source that is not there; one that another directory generates (the stubs and headers of
#     an .idl, a message file), and that directory
#   - a header it includes that its include path does not reach: generated elsewhere (which then
#     builds first), elsewhere in the tree, or nowhere
#   - a processor switch with no ARM case that ends in #error; sources of the other machines
#     (I386_SOURCES) with none for ARM; inline assembly outside such a switch
#   - what the compiler of today refuses that the one of 2001 took: a string literal against a
#     macro name, a static operator new, a dependent type without typename, a reference to a
#     pointer to const bound to a plain pointer, an implicit int after extern "C"
# and the order to build them in, each after what it needs.
#
# Run in the build container (build/xpscan.sh):  xpscan.pl OUT COMPONENT...
#   OUT/report.txt   the findings, the components with most first
#   OUT/order.lst    the components, each after those it needs
#   OUT/edges.txt    "component<TAB>needs<TAB>why"
use strict; use warnings;
my ($out, @targets) = @ARGV; die "usage: xpscan.pl OUT COMPONENT...\n" unless @targets;
my $NT = "/work/nt"; my $V = "/work/RASPI/obj/xp/tree"; my $REP = $ENV{REPORT} || "/work/report";
my $ARCH = qr/\b(_X86_|_M_IX86|i386|_IA64_|_M_IA64|_AMD64_|_M_AMD64|_ALPHA_|_M_ALPHA|_AXP64_|_MIPS_|_PPC_|_M_MRX000|_M_PPC)\b/;
my $ARM = qr/\b(_ARM_|_M_ARM|ARM)\b/;
system("mkdir", "-p", $out);

# the libraries of the tree and the directories that make each; the interfaces and message files
my (%libdirs, %gen);
if (open(my $f, "<", "$REP/libindex.txt")) { while (<$f>) { chomp; my ($l, $d) = split /\t/; push @{$libdirs{lc $l}}, $d if defined $d } }
# (the directory of the NT build of an interface before that of Windows 9x, and before the copy the SDK has of it)
if (open(my $f, "<", "$REP/genindex.txt")) {
    my %all; while (<$f>) { chomp; my ($n, $d) = split /\t/; push @{$all{lc $n}}, $d if defined $d }
    for my $n (keys %all) {
        my @d = sort { ($a =~ m{chicago|win9x|w95|cairo|^public/}i) <=> ($b =~ m{chicago|win9x|w95|cairo|^public/}i) } @{$all{$n}};
        $gen{$n} = $d[0];
    }
}
# pick LIBRARY COMPONENT [UNDER]: of the directories that make a library of that name, one below
# UNDER if any (the directory its path names, which has no sources itself: ..\hwdb\$(O)\utils.lib),
# else the nearest to the component that links it (unicode.lib of cryptoapi\common, not of a keyboard)
sub pick {
    my ($lib, $c, $under, $path) = @_;
    my @c = grep { !m{wow6432|chicago|win9x|w95|nec_98|/win95|/fe$|/server$|/kmode$|/boot$}i } @{$libdirs{lc $lib} || []};
    if (defined $under) { my @u = grep { m{^\Q$under\E/}i } @c; @c = @u if @u }
    # (the directory that publishes a library of that name where the path of the one linked puts
    # it, $(WINDOWS_LIB_PATH)\directui.lib: the library of duser\directui, not the DLL of another)
    my $mac = !defined $path ? undef : $path =~ m{public/internal/(\w+)/lib}i ? uc($1) . "_LIB_PATH" : $path =~ m{public/sdk/lib}i ? "SDK_LIB_PATH" : undef;
    my %pub;
    if (defined $mac && @c > 1) {
        for my $d (@c) {
            my $v = ci("$V/$d") or next; my $t = "";
            for my $dir ($v, ci("$v/..")) {
                next unless defined $dir; my $e = entries($dir);
                for my $f (grep { defined } $e->{sources}, $e->{"sources.inc"}) { next if $dir ne $v && $f eq ($e->{sources} // ""); if (open(my $h, "<:raw", "$dir/$f")) { local $/; $t .= <$h> } }
            }
            next unless $t =~ /PASS1_PUBLISH/ && $t =~ /\$\(\Q$mac\E\)/i;
            # (and in the same place there: $(WINDOWS_LIB_PATH)\obj\duser.lib is not $(WINDOWS_LIB_PATH)\duser.lib)
            my $inobj = ($t =~ /\$\(\Q$mac\E\)\\(?:\$\(_OBJ_DIR\)|obj)\\/i) ? 1 : 0;
            $pub{$d} = ($inobj == ($path =~ m{/lib/(?:arm/)?obj/|/lib/obj/}i ? 1 : 0)) ? 2 : 1;
        }
    }
    my @p = split m{/}, lc($c // "");
    my $near = sub { my @q = split m{/}, lc $_[0]; my $i = 0; $i++ while $i < @p && $i < @q && $p[$i] eq $q[$i]; $i };
    @c = sort { ($pub{$b} // 0) <=> ($pub{$a} // 0) || $near->($b) <=> $near->($a) || ($a !~ m{/(daytona|winnt|usa|nt|umode|client)$}) <=> ($b !~ m{/(daytona|winnt|usa|nt|umode|client)$}) || length($a) <=> length($b) } @c;
    for my $d (@c) { return $d if has_sources($d) }
    for my $d (@c) { for my $s (qw(daytona winnt nt unicode usa)) { return "$d/$s" if has_sources("$d/$s") } }
    return $c[0];
}
# a path of the view whatever the case of its names; nothing if it is not there
my %ls;
sub entries { my $d = shift; $ls{$d} //= do { my %h; if (opendir(my $h, $d)) { $h{lc $_} = $_ for readdir $h } \%h } }
sub ci {
    my $p = shift; $p =~ tr{\\}{/}; my @out;
    for my $c (split m{/+}, $p) {
        next if $c eq "" || $c eq ".";
        if ($c eq "..") { pop @out; next }
        my $e = entries("/" . join("/", @out)); my $n = $e->{lc $c}; return undef unless defined $n;
        push @out, $n;
    }
    return "/" . join("/", @out);
}
sub norm { my $p = shift; $p =~ tr{\\}{/}; my @o; for (split m{/+}, $p) { next if $_ eq "" || $_ eq "."; if ($_ eq "..") { pop @o } else { push @o, $_ } } return join("/", @o) }
sub has_sources { my $c = shift; my $d = ci("$V/$c") or return 0; return exists entries($d)->{sources} }
sub macros {
    my $c = shift; my %m;
    my $d = ci("$V/$c") or return undef; my $s = entries($d)->{sources} or return undef;
    (my $rel = "$d/$s") =~ s{^\Q$V\E}{$NT};
    for (`bash /work/RASPI/build/srcmacro.sh "$rel" "*" 2>/dev/null`) { chomp; $m{$1} = $2 if /^([A-Za-z0-9_]+)=(.*)$/ }
    return \%m;
}

my (%comp, @queue, %edge, %nobuilder, @order);
# (a directory of directories named as what makes something: its NT build below it)
sub buildable { my $d = shift; return $d if !defined $d || has_sources($d); for my $s (qw(daytona winnt nt unicode usa client server dll)) { return "$d/$s" if has_sources("$d/$s") } return $d }
sub need { my ($c, $d, $why) = @_; $d = buildable($d); return if !defined $d || lc $d eq lc $c; $edge{$c}{$d} //= $why; push @queue, $d unless $comp{lc $d} }
my %whole; @queue = @targets; $whole{lc $_} = 1 for @targets;
while (defined(my $c = shift @queue)) {
    next if $comp{lc $c}; my $r = $comp{lc $c} = { name => $c, issues => [] };
    my $m = macros($c);
    if (!$m) { push @{$r->{issues}}, [0, "build", "no sources file: a directory of directories, or not in the tree"]; next }
    $r->{mac} = $m;
    if (($m->{TARGETTYPE} // "") eq "") { push @{$r->{issues}}, [0, "build", "its sources file gives no TARGETTYPE (not understood by srcmacro.sh)"]; next }
    # (a DLL or program another only links against: its import library is all that one needs of
    # it, which its export definition gives; it is not read further unless asked for itself)
    if (!$whole{lc $c} && $m->{TARGETTYPE} =~ /^(DYNLINK|PROGRAM|PROGLIB|EXPORT_DRIVER|DRIVER|GDI_DRIVER)$/) { $r->{import} = 1; delete $r->{mac}; next }
    # what it links
    for my $l (split " ", join(" ", map { $m->{$_} // "" } qw(TARGETLIBS LINKLIBS UMLIBS OBJLIBFILES))) {
        (my $p = $l) =~ tr{\\}{/}; next unless $p =~ /\.lib$/i; my ($b) = $p =~ m{([^/]+)$};
        next if $b =~ /^(libc\w*|libcmt\w*|libcntpr|msvcrt\w*|msvcirt|oldnames|libcp\w*|nt|ntdll|hal|ntoskrnl|chkstk|int64|bufferoverflow\w*)\.lib$/i;
        my ($d, $under);
        if ($p =~ m{^(.*)/obj/arm/[^/]+$} || $p =~ m{^(.*)/obj/[^/]+$}) {
            $d = $1; $d = $d =~ m{^\Q$NT\E/(.*)} ? $1 : norm("$c/$d");
            $under = $d unless has_sources($d);
            $under = $d unless has_sources($d);
            $d = undef unless has_sources($d);
        }
        $d //= pick($b, $c, $under, $p);
        if (defined $d) { my $v = ci("$V/$d"); ($d = $v) =~ s{^\Q$V\E/}{} if $v; need($c, $d, "links $b") }
        else { $nobuilder{lc $b}{$c} = 1 }
    }
}

# the headers there are anywhere in the view, by name; those the published directories make and
# publish (NTTARGETFILE0, PASS0_PUBLISH and the interfaces of */published/*), and the directory of each
my (%allhdr, %pubhdr);
for (`find -L $V -type f -not -path "*/obj/*" \\( -iname "*.h" -o -iname "*.hxx" -o -iname "*.hpp" -o -iname "*.inl" \\) -printf "%f\\n" 2>/dev/null`) { chomp; $allhdr{lc $_} = 1 }
for my $s (`ls -d $V/*/published/sources $V/*/published/*/sources $V/*/published/*/*/sources 2>/dev/null`) {
    chomp $s; (my $d = $s) =~ s{/sources$}{}; $d =~ s{^\Q$V\E/}{}; my $m = macros($d) or next;
    for my $t (split " ", join(" ", map { $m->{$_} // "" } qw(NTTARGETFILE0 PASS0_PUBLISH SOURCES))) {
        $t =~ tr{\\}{/}; $t =~ s/[{}=;]/ /g;
        for my $q (split " ", $t) { my ($b) = $q =~ m{([^/]+)$}; next unless defined $b; $b = "$1.h" if $b =~ /^(.*)\.idl$/i; $pubhdr{lc $b} //= $d if $b =~ /\.(h|hxx|inl|rh)$/i }
    }
}
# what the makefiles of a project make in their $(O) (unsup.h of wininet\inc, keysvc.h of
# keysvc\server): the directory that makes NAME, the nearest to the component that asks
my (%mk, %mkdone, %mkfrom, %into, %uses);
sub mkgen {
    my ($c, $name) = @_; my ($top) = $c =~ m{^([^/]+)};
    if (!$mkdone{lc $top}++) {
        for my $f (`find -L $V/$top -type f \\( -iname sources -o -iname sources.inc -o -iname makefile.inc -o -iname makefil0 \\) 2>/dev/null`) {
            chomp $f; open(my $h, "<:raw", $f) or next; (my $d = $f) =~ s{/[^/]+$}{}; $d =~ s{^\Q$V\E/}{};
            # (in the $(O) of that directory, or of the one a path before it names: ..\inc\$(O)\x_i.c,
            # which a rule of a uuid directory copies from the directory of the interfaces)
            while (my $l = <$h>) {
                # (a directory whose MIDL puts its stubs or identifiers in the $(O) of another,
                # MIDL_UUIDDIR=..\uuid\$(O) of ctf\inc: that other is built after it)
                if ($l =~ /^\s*(?:MIDL_UUIDDIR|PASS0_SOURCEDIR|PASS0_CLIENTDIR|PASS0_SERVERDIR|PASS0_HEADERDIR)\s*=\s*(\.\.[\\\/][\w.\\\/-]*?)[\\\/]?\$\(?O\)?\s*$/i) { push @{$into{lc norm("$d/$1")}}, $d }
                # (or that names the $(O) of another by a macro of its own, RPC_SOURCE_DIR=..\rpc\$(O) of
                # certsrv's idl\com, whose rules copy stubs from there: it is built after that other)
                elsif ($l =~ /^\s*\w+\s*=\s*(\.\.[\\\/][\w.\\\/-]*?)[\\\/]?\$\(?O\)?\s*$/) { push @{$uses{lc $d}}, norm("$d/$1") }
                while ($l =~ /((?:\.\.?[\\\/][\w.\\\/-]*?)?)\$\(?O\)?[\\\/]([\w.-]+\.(?:h|hxx|c|cpp|cxx|inl|idl))\b/gi) {
                    my ($pre, $name) = ($1, $2); my $w = $pre ne "" ? norm("$d/$pre") : $d;
                    if ($pre ne "") { unshift @{$mk{lc $name}}, $w; push @{$mkfrom{lc $name}}, [$d, $w] } else { push @{$mk{lc $name}}, $w }
                }
            }
        }
    }
    my @d = grep { lc $_ ne lc $c } @{$mk{lc $name} || []}; return undef unless @d;
    my @p = split m{/}, lc $c;
    my $score = sub { my @q = split m{/}, lc $_[0]; my $i = 0; $i++ while $i < @p && $i < @q && $p[$i] eq $q[$i]; $i };
    return (sort { $score->($b) <=> $score->($a) || length($a) <=> length($b) } @d)[0];
}
# the sources of each component
my %hdrcache;
sub scan_file {
    my ($r, $file, $incs, $local) = @_;
    open(my $f, "<:raw", $file) or return; my @fr; my $n = 0; my (@br, $pend); my $cxx = $file =~ /\.(cpp|cxx|hxx|hpp|h|inl)$/i; (my $short = $file) =~ s{^\Q$V\E/}{};
    my $x86dir = $file =~ m{/(i386|ia64|amd64|alpha|axp64|mips|ppc|win9x|w95|chicago)/}i;
    while (my $l = <$f>) {
        $n++; $l =~ s/[\r\n]+$//;
        if ($l =~ /^\s*#\s*(if|ifdef|ifndef|elif|else|endif|error|include)\b(.*)/) {
            my ($d, $rest) = ($1, $2);
            if ($d =~ /^if/) { push @fr, { arch => ($rest =~ $ARCH ? 1 : 0), arm => ($rest =~ $ARM ? 1 : 0), x86now => ($d ne "ifndef" && $rest =~ $ARCH && $rest !~ $ARM ? 1 : 0), line => $n } }
            elsif ($d eq "elif" && @fr) { $fr[-1]{arch} ||= ($rest =~ $ARCH ? 1 : 0); $fr[-1]{arm} ||= ($rest =~ $ARM ? 1 : 0); $fr[-1]{x86now} = ($rest =~ $ARCH && $rest !~ $ARM ? 1 : 0) }
            elsif ($d eq "else" && @fr) { $fr[-1]{x86now} = 0; $fr[-1]{else} = 1 }
            elsif ($d eq "endif") { pop @fr }
            elsif ($d eq "error" && @fr && $fr[-1]{arch} && !$fr[-1]{arm} && !$fr[-1]{x86now} && !$x86dir) {
                push @{$r->{issues}}, [3, "arm", "$short($n): processor switch (from line $fr[-1]{line}) has no ARM case: #error$rest"];
            }
            elsif ($d eq "include" && $rest =~ /^\s*[<"]([^>"]+)[>"]/ && !grep { $_->{x86now} } @fr) { $incs->{$1} //= "$short($n)" }
            next;
        }
        next if $x86dir || grep { $_->{x86now} } @fr;
        if ($l =~ /\b_?_asm\b/ && $l !~ m{^\s*//}) { $r->{asm}{$short} //= $n }
        if ($cxx && $l =~ /[{}]|\b(class|struct|union)\b/) {     # (roughly: which braces are those of a class)
            (my $t = $l) =~ s{//.*}{}; $t =~ s/"(?:[^"\\]|\\.)*"//g;
            $pend = 1 if $t =~ /\b(class|struct|union)\b[^;]*$/;
            for my $ch ($t =~ /[{}]/g) { if ($ch eq "{") { push @br, $pend ? 1 : 0; $pend = 0 } else { pop @br } }
            $pend = 0 if $t =~ /;\s*$/;
        }
        next unless $l =~ /["<:]|operator|extern/;
        my $w;
        if ($l =~ /"/ && $l !~ m{^\s*(//|#\s*(include|pragma|error|if|elif))}) {
            my ($pk, $pv) = ("", "");
            while ($l =~ /\G(?:("(?:[^"\\]|\\.)*")|('(?:[^'\\]|\\.)*')|([A-Za-z_]\w*)|(\s+)|(\/\/.*)|(.))/gc) {
                last if defined $5;
                my ($k, $v) = defined $1 ? ("s", $1) : defined $3 ? ("i", $3) : ("o", "");
                $w = "string literal against a macro name (needs a space): $v" if $pk eq "s" && $k eq "i" && $v =~ /^[A-Z_][A-Z0-9_]{2,}$/;
                $w = "string literal against a macro name (needs a space): $pv" if $pk eq "i" && $k eq "s" && $pv =~ /^[A-Z_][A-Z0-9_]{2,}$/ && $pv !~ /^(LR?|U8?|TEXT)$/;
                $w = "narrow string literal against a wide one (\"...\"L\"...\")" if $pk eq "s" && $k eq "i" && $v eq "L" && $l =~ /\G"/;
                ($pk, $pv) = ($k, $v);
            }
        }
        $w = "static operator new/delete outside a class" if $l =~ /^\s*static\b[^;(]*\boperator\s+(new|delete)\b/ && !grep { $_ } @br;
        $w = "dependent type without typename" if $l =~ /^\s*(?!typename\b)[A-Za-z_]\w*<[^;=()]+>::[A-Za-z_]\w*\s*[\*&]*\s*$/ && $l !~ /::(operator|~)/;
        $w = "reference to pointer to const bound to a plain pointer" if $l =~ /\bconst\s+\w+\s*\*\s*&\s*\w+\s*\([^)]*\)\s*\{\s*return\s*\(?\s*\w+\s*\)?\s*;/;
        $w = "implicit int after extern \"C\"" if $l =~ /^extern\s+"C"\s+[A-Za-z_]\w*\s*\(\s*$/;
        push @{$r->{issues}}, [2, "compiler", "$short($n): $w"] if $w;
    }
}
for my $r (values %comp) {
    my $m = $r->{mac} or next; my $c = $r->{name}; my $dir = ci("$V/$c") or next;
    my (%incs, %made);
    # what another directory puts in its $(O) (the makefiles of its project read first), and the
    # $(O) of other directories on its include path: those are built before it
    mkgen($c, "");
    need($c, $_, "puts its stubs in its \$(O)") for @{$into{lc $c} || []};
    for my $u (@{$uses{lc $c} || []}) { need($c, $u, "its rules take files of its \$(O)") if has_sources($u) }
    for my $i (split /;/, ($m->{INCLUDES} // "")) {
        (my $p = $i) =~ tr{\\}{/}; $p =~ s/^\s+|\s+$//g;
        if ($p !~ m{/obj/arm(/|$)}i && $p !~ m{^/} && $p =~ m{^\.\.}) {
            # (or a directory beside it that makes headers where it stands, of its interfaces and
            # message files: ..\idl of spoolss\perf, whose messages.h MC writes there)
            my $d = norm("$c/$p"); my $v = ci("$V/$d") or next; my $e = entries($v); next unless $e->{sources};
            ($d = $v) =~ s{^\Q$V\E/}{}; next if lc $d eq lc $c;
            if (open(my $sf, "<:raw", "$v/$e->{sources}")) { local $/; my $t = <$sf>; need($c, $d, "includes from it, which makes headers there") if $t =~ /\.(idl|mc)\b/i }
            next;
        }
        next unless $p =~ m{^(.*?)/obj/arm(/|$)}i; my $d = $1;
        if ($d =~ m{^\Q$NT\E/(.*)}i) { $d = $1 } elsif ($d =~ m{^/}) { next } else { $d = norm("$c/$d") }
        my $v = ci("$V/$d") or next; ($d = $v) =~ s{^\Q$V\E/}{};
        need($c, $d, "includes from its \$(O)") if has_sources($d);
    }
    # what it makes itself: of its interfaces and message files, of its makefile
    for my $s (split " ", join(" ", map { $m->{$_} // "" } qw(SOURCES NTTARGETFILE0 NTTARGETFILES PASS0_PUBLISH))) {
        (my $p = $s) =~ tr{\\}{/}; $p =~ s/[{}=;]/ /g;
        for my $q (split " ", $p) { my ($b) = $q =~ m{([^/]+)$}; next unless defined $b; $made{lc $b} = 1; if ($b =~ /^(.*)\.(idl|mc)$/i) { $made{lc "$1$_"} = 1 for qw(.h _c.c _s.c _i.c _p.c .tlb .rc) } }
    }
    my @src = split " ", ($m->{SOURCES} // "") . " " . ($m->{ARM_SOURCES} // "");
    my @files;
    for my $s (@src) {
        (my $p = $s) =~ tr{\\}{/}; next unless $p =~ /\.(c|cpp|cxx|asm|s)$/i; my ($b) = $p =~ m{([^/]+)$};
        if ($p =~ m{(^|/)obj/arm/}) {
            # (one a rule of its makefile copies from the $(O) of another directory: that one first)
            mkgen($c, $b); for my $e (@{$mkfrom{lc $b} || []}) { need($c, $e->[1], "makes $b") if lc $e->[0] eq lc $c }
            next if $made{lc $b};
            (my $stem = lc $b) =~ s/(_c|_s|_i|_p|_c_stub|_s_stub)?\.\w+$//;
            my $g = $gen{$stem} // mkgen($c, $b);
            if ($g && lc $g ne lc $c) { push @{$r->{issues}}, [1, "order", "generated source $b comes from $g"]; need($c, $g, "generates $b") }
            elsif (!$g) { push @{$r->{issues}}, [3, "missing", "generated source $s: nothing in the tree is known to make it"] }
            next;
        }
        my $f = ci($p =~ m{^/} ? ($p =~ s{^\Q$NT\E}{$V}r) : "$dir/$p");
        if (!$f) { (my $st = $p) =~ s/\.\w+$//; for my $e (qw(c cpp cxx)) { $f = ci("$dir/$st.$e") and last } }
        if (!$f && $p !~ m{/}) { $f = ci("$dir/../$p") }
        if ($f) { push @files, $f } else { push @{$r->{issues}}, [3, "missing", "source $s is not there"] unless $made{lc $b} }
    }
    my $i386 = join(" ", grep { /\.(c|cpp|cxx|asm)$/i } split " ", ($m->{I386_SOURCES} // ""));
    push @{$r->{issues}}, [3, "arm", "sources of x86 with none for ARM: $i386"] if $i386 ne "" && ($m->{ARM_SOURCES} // "") !~ /\S/;
    # its sources and the headers beside them
    my %seen; my @hdrs;
    for my $d (grep { defined } $dir, ci("$dir/.."), (grep { defined } map { ci(m{^[\\/]nt[\\/]}i ? (s{^[\\/]nt}{$V}ir) : m{^/} ? (s{^\Q$NT\E}{$V}r) : "$dir/$_") } grep { !m{public[\\/]|obj[\\/]} && /\S/ } split /;/, ($m->{INCLUDES} // ""))) {
        next if $seen{$d}++ || $d !~ m{^\Q$V\E/[^/]+/[^/]+}; my $e = entries($d);
        push @hdrs, map { "$d/$e->{$_}" } grep { /\.(h|hxx|hpp|inl|inc)$/ } keys %$e;
    }
    scan_file($r, $_, \%incs, 1) for @files, grep { -s $_ && -s _ < 2_000_000 } @hdrs;
    push @{$r->{issues}}, [2, "arm", "inline assembly outside a processor switch: " . join(", ", grep { defined } (map { "$_($r->{asm}{$_})" } sort keys %{$r->{asm}})[0 .. 3])] if $r->{asm};
    # what it includes
    my @path = grep { defined } map { ci(m{^[\\/]nt[\\/]}i ? (s{^[\\/]nt}{$V}ir) : m{^/} ? (s{^\Q$NT\E}{$V}r) : "$dir/$_") } grep { /\S/ } split /;/, ($m->{INCLUDES} // "");
    push @path, grep { defined } $dir, ci("$dir/.."), map { ci("$V/$_") } qw(public/sdk/inc public/sdk/inc/crt public/ddk/inc public/sdk/inc/atl30 public/sdk/inc/mfc42 public/internal/base/inc public/oak/inc);
    for my $h (sort keys %incs) {
        my ($b) = $h =~ m{([^/\\]+)$}; next if $made{lc $b};
        next if grep { ci("$_/$h") } @path;
        (my $stem = lc $b) =~ s/(_c|_s|_i|_p)?\.\w+$//;
        # (the directory whose makefile puts it where it is included from before the one of its interface)
        if (my $g = (!$allhdr{lc $b} && mkgen($c, $b)) || $gen{$stem}) { next if lc $g eq lc $c; push @{$r->{issues}}, [1, "order", "$incs{$h}: <$h> is generated in $g"]; need($c, $g, "generates $h"); next }
        next if $h =~ m{^/} || $h =~ /^\w:/;
        if (!$allhdr{lc $b} and my $g = mkgen($c, $b)) { push @{$r->{issues}}, [1, "order", "$incs{$h}: <$h> is made in $g"]; need($c, $g, "makes $h"); next }
        if (my $g = $pubhdr{lc $b}) { next if lc $g eq lc $c; push @{$r->{issues}}, [1, "order", "$incs{$h}: <$h> is published by $g"]; need($c, $g, "publishes $h"); next }
        # (somewhere in the tree: a matter of the include path, not listed)
        if ($allhdr{lc $b}) { $r->{pathonly}++; next }
        next if $h =~ /^(windows|stdio|stdlib|string|stdarg|stddef|limits|ctype|malloc|memory|time|math|setjmp|excpt|tchar|wchar|process|io|fcntl|assert|errno|search|float|locale|signal|conio|direct|new|iostream|fstream|share|dos|crtdbg)\.h$/i || $h !~ /\./;
        push @{$r->{issues}}, [2, "header", "$incs{$h}: <$h> is not on its include path, nor known to be generated"];
    }
}
# (components the scan added by what generates a source or header: read too, for the order)
while (defined(my $c = shift @queue)) { next if $comp{lc $c}; $comp{lc $c} = { name => $c, issues => [], late => 1 } }

# the order: each after what it needs
my %state;
sub visit { my $c = shift; return if $state{lc $c}; $state{lc $c} = 1; visit($_) for sort keys %{$edge{$c} || {}}; push @order, $c }
visit($_) for @targets, sort map { $_->{name} } values %comp;
open(my $o, ">", "$out/order.lst") or die; print $o $_, ($comp{lc $_}{import} ? "\timport library only" : ""), "\n" for @order; close $o;
open($o, ">", "$out/edges.txt") or die; for my $c (sort keys %edge) { print $o "$c\t$_\t$edge{$c}{$_}\n" for sort keys %{$edge{$c}} } close $o;
open($o, ">", "$out/report.txt") or die;
my %count; for my $r (values %comp) { $count{$_->[1]}++ for @{$r->{issues}} }
printf $o "%d components for: %s\n", scalar(keys %comp), join(" ", @targets);
printf $o "%d to build whole, %d only for their import library (order.lst)\n", scalar(grep { !$_->{import} } values %comp), scalar(grep { $_->{import} } values %comp);
printf $o "findings: %s\n\n", join(", ", map { "$count{$_} $_" } sort keys %count);
print $o "LIBRARIES NOTHING IN THE TREE IS KNOWN TO MAKE\n"; print $o "  $_  (", join(", ", (sort keys %{$nobuilder{$_}})[0 .. 1]), ")\n" for sort keys %nobuilder;
for my $r (sort { @{$b->{issues}} <=> @{$a->{issues}} || $a->{name} cmp $b->{name} } values %comp) {
    next unless @{$r->{issues}};
    print $o "\n$r->{name}", ($r->{mac} ? "  ($r->{mac}{TARGETNAME}, $r->{mac}{TARGETTYPE})" : ""), "\n";
    my %once; print $o "  [$_->[1]] $_->[2]\n" for grep { !$once{$_->[2]}++ } sort { $b->[0] <=> $a->[0] || $a->[2] cmp $b->[2] } @{$r->{issues}};
}
close $o;
printf "%d components, %d with findings (%s); %d libraries with no builder -> %s/report.txt\n", scalar(keys %comp), scalar(grep { @{$_->{issues}} } values %comp), join(", ", map { "$count{$_} $_" } sort keys %count), scalar(keys %nobuilder), $out;
