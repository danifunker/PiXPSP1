#!/usr/bin/perl
# mfcsync.pl OLDINC NEWINC SRCDIR [-n]: bring the definitions of MFC's sources (VC6) to the declarations of the
# headers the tree has (public\sdk\inc\mfc42, which are those of the 64-bit MFC 4.2): for each member function
# whose declaration differs between the two sets of headers, the definition "Class::Name(...)" in SRCDIR gets
# the return type and the parameter types of the new declaration. Reports what it could not match.
use strict;
my ($OLD, $NEW, $SRC, $dry) = @ARGV;
my %KW = map { $_ => 1 } qw(virtual afx_msg static inline _AFXWIN_INLINE _AFX_INLINE _AFXCOLL_INLINE _AFXCMN_INLINE
    _AFXDLGS_INLINE _AFXEXT_INLINE _AFXOLE_INLINE _AFXCTL_INLINE _AFXDISP_INLINE _AFXSOCK_INLINE _AFXISAPI_INLINE
    _AFXINET_INLINE _AFXRICH_INLINE _AFXDAO_INLINE _AFXDB_INLINE _AFXDLL_INLINE _AFX_PUBLIC_INLINE AFX_INLINE explicit friend);

sub slurp { my $f = shift; open my $h, "<", $f or return undef; local $/; my $t = <$h>; $t =~ s/\r//g; $t }

# the declarations of a header: "Class::Name" => [ { ret, params => [...], text } ... ] in order
sub decls {
    my $t = shift; my %d;
    $t =~ s/\r//g; $t =~ s{/\*.*?\*/}{ }gs; $t =~ s{//[^\n]*}{}g; $t =~ s/^\s*#[^\n]*(\\\n[^\n]*)*//mg;
    $t =~ s/\b(public|protected|private)\s*:(?!:)//g; $t =~ s/\b(DECLARE|BEGIN|END|INIT|IMPLEMENT)_\w+\s*\([^()]*\)//g;
    $t =~ s/\bAFX_NOVTABLE\b|\bAFX_CLASS_(EXPORT|IMPORT)\b|\bAFX_EXT_CLASS\b//g;
    my @scope; my $depth = 0; my $pend;
    # tokens: statements split at ; { }
    while ($t =~ /\G(.*?)([;{}])/gs) {
        my ($s, $p) = ($1, $2); $s =~ s/\s+/ /g; $s =~ s/^ | $//g;
        $s =~ s/^(public|protected|private|DECLARE_\w+\([^)]*\)) ?:? ?//g while $s =~ /^(public|protected|private) ?:/;
        if ($p eq "{") {
            $depth++;
            if ($s =~ /^(?:template ?<[^>]*> ?)?(?:class|struct|union)\s+(?:\w+\s+)*?(\w+)\s*(?::[^;]*)?$/ ) { push @scope, [ $1, $depth ]; next; }
        }
        if ($p eq "}") { pop @scope if @scope && $scope[-1][1] == $depth; $depth--; next; }
        next unless @scope && $scope[-1][1] == $depth - ($p eq "{" ? 1 : 0);
        next unless $s =~ /^(.*?)\b(~?\w+|operator\s*\S+?)\s*\((.*)\)\s*(const)?\s*(?:=\s*0)?\s*(?::.*)?$/s;
        my ($ret, $name, $par, $const) = ($1, $2, $3, $4);
        next if $name =~ /^(if|while|for|switch|return|sizeof|ASSERT|VERIFY|DECLARE_\w+|BEGIN_\w+|END_\w+|INTERFACE_PART|STDMETHOD_?|DEFINE_\w+)$/;
        $ret = join " ", grep { !$KW{$_} } split / /, $ret; $ret =~ s/\b(AFX_CDECL|PASCAL|CALLBACK|AFXAPI|AFX_DATA)\b ?//g; $ret =~ s/ $//;
        push @{ $d{"$scope[-1][0]::$name"} }, { ret => $ret, params => [ params($par) ], const => $const || "" };
    }
    \%d
}

# a parameter list split at its top-level commas, default values removed
sub params {
    my $p = shift; my @r; my ($d, $cur) = (0, "");
    for my $c (split //, $p) {
        if ($c eq "(" || $c eq "<") { $d++ } elsif ($c eq ")" || $c eq ">") { $d-- }
        if ($c eq "," && $d == 0) { push @r, $cur; $cur = ""; next }
        $cur .= $c;
    }
    push @r, $cur if $cur =~ /\S/;
    for (@r) { s/\s+/ /g; s/^ | $//g; s/ ?=[^=].*$// unless /\(\s*\w*\s*\*/; }
    @r = () if @r == 1 && $r[0] eq "void";
    @r
}

# the type of a parameter (its text without the name) and the name
sub ptype {
    my $p = shift;
    return ($p, "") if $p =~ /\(/;                       # a pointer to a function: as a whole
    if (my ($ty, $nm) = $p =~ /^(.*[\s*&])(\w+)(?:\s*\[\s*\w*\s*\])?$/) { return ($ty, $nm) if $ty =~ /\w/ && $ty !~ /^\s*(?:const|unsigned|signed|struct|class)\s*$/ }
    ($p, "")
}
sub norm { my $s = shift; $s =~ s/\s+//g; $s }

my %change;   # Class::Name => [ [olddecl, newdecl] ... ]
opendir my $dh, $OLD or die "no $OLD\n";
for my $f (sort readdir $dh) {
    next unless $f =~ /\.(h|inl)$/i;
    my $o = slurp("$OLD/$f"); my $n = slurp("$NEW/" . lc $f); next unless defined $o && defined $n;
    my ($do, $dn) = (decls($o), decls($n));
    for my $k (sort keys %$do) {
        my ($lo, $ln) = ($do->{$k}, $dn->{$k}); next unless $ln;
        # overloads paired by number of parameters, in order
        my %byn; push @{ $byn{ scalar @{ $_->{params} } } }, $_ for @$ln;
        my %seen;
        for my $od (@$lo) {
            my $c = $byn{ scalar @{ $od->{params} } } or next;
            my $i = $seen{ scalar @{ $od->{params} } }++; my $nd = $c->[$i] or next;
            my $so = join "|", norm($od->{ret}), map { norm((ptype($_))[0]) } @{ $od->{params} };
            my $sn = join "|", norm($nd->{ret}), map { norm((ptype($_))[0]) } @{ $nd->{params} };
            push @{ $change{$k} }, [ $od, $nd, $f ] if $so ne $sn;
        }
    }
}
printf STDERR "%d declarations differ\n", scalar map { @$_ } values %change;

my ($done, $missed) = (0, 0);
opendir my $sh, $SRC or die "no $SRC\n";
my @files = grep { /\.(cpp|inl|h)$/i && -f "$SRC/$_" } sort readdir $sh;
my %text; my %crlf;
for my $f (@files) { open my $h, "<", "$SRC/$f" or next; local $/; my $t = <$h>; $crlf{$f} = ($t =~ /\r\n/); $t =~ s/\r//g; $text{$f} = $t }
for my $k (sort keys %change) {
    my ($cls, $name) = split /::/, $k, 2;
    for my $ch (@{ $change{$k} }) {
        my ($od, $nd, $hf) = @$ch; my $hit = 0;
        for my $f (@files) {
            my $t = \$text{$f};
            # every definition "Class::Name(" followed by a parameter list and a body
            my $pos = 0;
            while ($$t =~ /((?:^|\n)[^\n;{}]*?)\b\Q$cls\E\s*::\s*\Q$name\E\s*\(/g) {
                my $rs = $-[0] + length($1) - length((split /\n/, $1, -1)[-1]); my $ps = $+[0];
                # the closing parenthesis
                my ($d, $i) = (1, $ps); while ($d && $i < length $$t) { my $c = substr($$t, $i, 1); $d++ if $c eq "("; $d-- if $c eq ")"; $i++ }
                my $par = substr($$t, $ps, $i - 1 - $ps);
                my $after = substr($$t, $i, 200); next unless $after =~ /^\s*(const)?\s*(:[^;]*?)?\{/s || $after =~ /^\s*(const)?\s*\n\s*(:|\{)/s;
                (my $parc = $par) =~ s{/\*.*?\*/}{}gs; $parc =~ s{//[^\n]*}{}g; my @dp = params($parc); next unless @dp == @{ $od->{params} };
                my $match = 1; my @np;
                for my $j (0 .. $#dp) {
                    my ($dt, $dn) = ptype($dp[$j]); my ($ot) = ptype($od->{params}[$j]); my ($nt, $nn) = ptype($nd->{params}[$j]);
                    if (norm($dt) eq norm($ot)) { my $x = norm($ot) eq norm($nt) ? $dp[$j] : ($dn eq "" ? $nd->{params}[$j] : "$nt$dn"); $x =~ s/(\w) (\w+)$/$1 $2/; push @np, $x }
                    elsif (norm($dt) eq norm($nt)) { push @np, $dp[$j] }
                    else { $match = 0; last }
                }
                next unless $match;
                my $newpar = $par;
                if (join("|", map { norm($_) } @np) ne join("|", map { norm($_) } @dp)) {
                    # replace parameter by parameter in the text as written, keeping its layout
                    my $q = $par; my $ok = 1;
                    for my $j (0 .. $#dp) {
                        next if norm($np[$j]) eq norm($dp[$j]);
                        my ($dt, $dn) = ptype($dp[$j]); my ($nt) = ptype($np[$j]);
                        my $re = join '\s*', map { quotemeta } grep { length } split /(\W)|\s+/, $dt; $re =~ s/(\\\s\*)+/\\s*/g;
                        my $re2 = join '\s*', map { quotemeta } ($dt =~ /(\w+|[^\w\s])/g);
                        (my $ntt = $nt) =~ s/\s+$//; my $sp = $dt =~ /\s$/ ? " " : "";
                        if ($dn ne "") { $ok = 0 unless $q =~ s/(^|[,(\s])$re2(\s*)\Q$dn\E\b/$1$ntt$sp$dn/s }
                        else { $ok = 0 unless $q =~ s/$re2/$np[$j]/s }
                    }
                    if ($ok) { $newpar = $q } else { next }
                }
                # the return type before the name
                my $head = substr($$t, $rs, $ps - $rs); my $newhead = $head;
                if (norm($od->{ret}) ne norm($nd->{ret}) && $od->{ret} ne "") {
                    my $re2 = join '\s*', map { quotemeta } ($od->{ret} =~ /(\w+|[^\w\s])/g);
                    $newhead =~ s/\b$re2(?=[\s*&]+(?:\w+\s+)*\Q$cls\E\s*::)/$nd->{ret}/s
                        or do { # the return type on the line before
                            my $before = substr($$t, 0, $rs);
                            if ($before =~ s/\b$re2(\s*)$/$nd->{ret}$1/s) { substr($$t, 0, $rs) = $before; my $delta = length($before) - $rs; $rs += $delta; $ps += $delta; $i += $delta; }
                        };
                }
                if ($newpar ne $par || $newhead ne $head) {
                    substr($$t, $rs, $i - 1 - $rs) = $newhead . $newpar; pos($$t) = $rs + length($newhead . $newpar);
                    $hit++; print "$f: $k\n";
                } else { $hit++ if norm($par) ne "" || 1; }
            }
        }
        if ($hit) { $done++ } else { $missed++; print "MISS $k ($hf): " . join(", ", @{ $od->{params} }) . " -> " . join(", ", @{ $nd->{params} }) . " ret $od->{ret} -> $nd->{ret}\n" }
    }
}
unless ($dry) {
    for my $f (@files) { my $t = $text{$f}; $t =~ s/\n/\r\n/g if $crlf{$f}; open my $h, "<", "$SRC/$f"; local $/; my $o = <$h>; close $h; next if $o eq $t; open $h, ">", "$SRC/$f" or die; print $h $t; close $h }
}
print STDERR "$done matched, $missed not found\n";
