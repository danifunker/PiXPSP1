#!/usr/bin/perl
# A setup card against the last good one (the user, 2026-11-26: "compare the output of the old card with the
# current card to identify any regressions"). That day a full rebuild put a 13 KB oleaut32.dll of forwarders
# in place of the real one; 32 images that take it (shell32, advapi32, userenv) were linked with names
# unresolved and the card build left them off, without a word that stopped anything.
#
#   xpcardcmp.pl OLD NEW [-v]     OLD, NEW: a card image (.img, or .img.xz), or a directory of its files
#
# Reports, of the files of the setup source (\arm, or \arm64 on a card of the ARM64 port):
#   GONE       on the old card and not on the new one
#   SHRUNK     under 60% of its old size (an image built without a part of its sources; a stub in its place)
#   EXPORTS    exported names the old file had and the new one lacks
#   IMPORTS    a DLL the new file loads that the new card does not have (and the old file did not load it,
#              or the old card had it)
#   MACHINE    not an ARM image where the old one was
#   NEW        (count; -v lists them)
# and ends with status 1 when there is a GONE, SHRUNK, EXPORTS, IMPORTS or MACHINE line: a regression.
# Files that are expected to go are named in build/card-expected-gone.lst (one a line, "#" comments), and
# an exported name that is expected to go as FILE:NAME. XPCARDCMP_GAPS names a second such list: the files the
# manifest has as a gap of the platform (build/pixp.sh, the compare stage, writes it).
use strict; use warnings;
use File::Temp qw(tempdir);
use File::Find;
my $v = grep { $_ eq "-v" } @ARGV; my ($old, $new) = grep { $_ ne "-v" } @ARGV;
die "usage: xpcardcmp.pl OLD NEW [-v]\n" unless defined $new;
(my $here = $0) =~ s{[^/]*$}{};
my %expected; for my $l ("${here}../build/card-expected-gone.lst", $ENV{XPCARDCMP_GAPS} // ()) { if (open(my $e, "<", $l)) { while (<$e>) { s/#.*//; s/^\s+|\s+$//g; $expected{lc $_} = 1 if length } } }

sub files {     # the files of a card: lower-case path -> the file on this machine
    my $c = shift; my $d = $c;
    if (!-d $c) {
        my $img = $c;
        if ($c =~ /\.xz$/) { my $t = tempdir(CLEANUP => 1, DIR => ($ENV{TMPDIR} // "/tmp")); $img = "$t/card.img"; system("xz -dkc '$c' > '$img'") == 0 or die "xpcardcmp: cannot unpack $c\n" }
        $d = tempdir(CLEANUP => 1, DIR => ($ENV{TMPDIR} // "/tmp"));
        for my $s ("arm64", "arm") { last if system("mcopy -s -n -Q -i '$img'\@\@1M ::$s '$d/' 2>/dev/null") == 0 && (-d "$d/$s" || -d "$d/\U$s") }
        die "xpcardcmp: no \\arm or \\arm64 on $c\n" unless grep { -d "$d/$_" } qw(arm ARM arm64 ARM64);
        
    }
    my %f; find({ no_chdir => 1, wanted => sub { return unless -f $_; (my $r = $_) =~ s{^\Q$d\E/}{}; $f{lc $r} = $_ } }, $d);
    return \%f;
}
sub pe {        # (machine, [exported names], [DLLs it imports]) of an image, or nothing
    my $f = shift; open(my $h, "<:raw", $f) or return; local $/; my $d = <$h>; close $h;
    return unless length($d) > 0x40 && substr($d, 0, 2) eq "MZ"; my $o = unpack("V", substr($d, 0x3c, 4));
    return unless $o + 0x100 < length($d) && substr($d, $o, 4) eq "PE\0\0";
    my ($mach, $nsec) = unpack("vv", substr($d, $o + 4, 4)); my $optsz = unpack("v", substr($d, $o + 20, 2));
    my $opt = $o + 24; my $dd = $opt + (unpack("v", substr($d, $opt, 2)) == 0x20b ? 112 : 96); my @sec;     # (PE32+: ARM64)
    for my $i (0 .. $nsec - 1) { my $s = $opt + $optsz + 40 * $i; last if $s + 40 > length $d; my ($vs, $va, $rs, $ro) = unpack("VVVV", substr($d, $s + 8, 16)); push @sec, [$va, $vs > $rs ? $vs : $rs, $ro] }
    my $off = sub { for (@sec) { return $_[0] - $_->[0] + $_->[2] if $_[0] >= $_->[0] && $_[0] < $_->[0] + $_->[1] } undef };
    my $str = sub { my $p = $off->($_[0]); return "" unless defined $p && $p < length $d; my $e = index($d, "\0", $p); $e < 0 ? "" : substr($d, $p, $e - $p) };
    my (@exp, @imp);
    my ($erva) = unpack("V", substr($d, $dd, 4));
    if ($erva && defined(my $e = $off->($erva))) {
        my ($nn, undef, $names) = unpack("VVV", substr($d, $e + 24, 12)); my $np = $off->($names);
        if (defined $np && $nn < 100000) { push @exp, $str->(unpack("V", substr($d, $np + 4 * $_, 4))) for 0 .. $nn - 1 }
    }
    my ($irva) = unpack("V", substr($d, $dd + 8, 4));
    if ($irva && defined(my $i = $off->($irva))) {
        for (my $k = 0; $k < 2000; $k++) { last if $i + 20 * $k + 20 > length $d; my ($oft, undef, undef, $name, $ft) = unpack("VVVVV", substr($d, $i + 20 * $k, 20)); last unless $name; push @imp, lc $str->($name) }
    }
    return ($mach, \@exp, \@imp);
}

my ($O, $N) = (files($old), files($new));
my %oname = map { (m{([^/]+)$})[0] => 1 } keys %$O; my %nname = map { (m{([^/]+)$})[0] => 1 } keys %$N;
my (@gone, @shrunk, @exports, @imports, @machine, @okgone);
for my $p (sort keys %$O) {
    my ($base) = $p =~ m{([^/]+)$};
    if (!exists $N->{$p}) { if ($expected{$base}) { push @okgone, $p } else { push @gone, $p } next }
    my ($so, $sn) = (-s $O->{$p}, -s $N->{$p});
    next unless $p =~ /\.(exe|dll|sys|cpl|ocx|drv|ax|scr|acm|tsp|ime|com|olb|tlb)$/;
    push @shrunk, sprintf("%-22s %9d -> %9d (%d%%)", $base, $so, $sn, $so ? 100 * $sn / $so : 0) if $so > 4096 && $sn < 0.6 * $so;
    my ($mo, $eo, $io) = pe($O->{$p}); my ($mn, $en, $in) = pe($N->{$p});
    next unless defined $mo;
    if (!defined $mn) { push @machine, "$base: no longer an image"; next }
    push @machine, sprintf("%s: machine %04x, was %04x", $base, $mn, $mo) if $mn != $mo;
    my %has = map { $_ => 1 } @$en; my @lost = grep { !$has{$_} && !$expected{lc "$base:$_"} } @$eo;
    push @exports, sprintf("%-22s %d of %d names lost: %s", $base, scalar @lost, scalar @$eo, join(" ", @lost[0 .. ($#lost > 7 && !$v ? 7 : $#lost)]) . ($#lost > 7 && !$v ? " ..." : "")) if @lost;
    my %was = map { $_ => 1 } @$io;
    my @unmet = grep { !$nname{$_} && !$oname{$_} && !$was{$_} } @$in;   # (a DLL that is GONE is reported once, there)
    push @imports, sprintf("%-22s loads %s, which the card does not have", $base, join(" ", @unmet)) if @unmet;
}
my @newf = grep { !exists $O->{$_} } sort keys %$N;
my $bad = 0;
for (["GONE", \@gone], ["SHRUNK", \@shrunk], ["EXPORTS", \@exports], ["IMPORTS", \@imports], ["MACHINE", \@machine]) {
    my ($t, $l) = @$_; next unless @$l; $bad += @$l;
    printf "%-8s %d\n", $t, scalar @$l; print "    $_\n" for @$l;
}
printf "NEW      %d%s\n", scalar @newf, $v ? "" : " (-v lists them)"; if ($v) { print "    $_\n" for @newf }
printf "gone as expected: %s\n", join(" ", @okgone) if @okgone;
printf "%d files on the old card, %d on the new: %s\n", scalar keys %$O, scalar keys %$N, $bad ? "$bad REGRESSIONS" : "no regression";
exit($bad ? 1 : 0);
