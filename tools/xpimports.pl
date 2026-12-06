#!/usr/bin/perl
# Check what an image imports against what the port's DLLs export: each DLL an image names must be
# there (in IMAGEDIR or one of the other directories), with every function the image takes of it.
# For the modules built of Wine's sources above all, which are written for newer systems than XP.
#   xpimports.pl IMAGEDIR[:DIR...] IMAGE...      one line for an image with nothing missing, else the names
#   xpimports.pl -r IMAGEDIR[:DIR...] IMAGE...   the same for every DLL they load in turn, and those of delay loads;
#                                                -l: only the files of that set, one a line (what to put on a disk)
#                                                -s: without the DLLs of delay loads (what must be there to start)
use strict; use warnings;
my ($rec, $list, $static) = (0, 0, 0); while (@ARGV && $ARGV[0] =~ /^-([rls])$/) { if ($1 eq "s") { $static = 1 } else { $rec = 1; $list = 1 if $1 eq "l" } shift }
my ($dirs, @imgs) = @ARGV;
die "usage: xpimports.pl IMAGEDIR[:DIR...] IMAGE...\n" unless @imgs;
my %file;
for my $d (split /:/, $dirs) { opendir(my $h, $d) or next; for (readdir $h) { $file{lc $_} //= "$d/$_" if -f "$d/$_" } }
sub pe {
    my ($f) = @_; open(my $h, "<:raw", $f) or return; local $/; my $d = <$h>;
    return unless substr($d, 0, 2) eq "MZ"; my $o = unpack("V", substr($d, 0x3c, 4));
    my ($nsec, $optsz) = (unpack("v", substr($d, $o + 6, 2)), unpack("v", substr($d, $o + 20, 2)));
    my $opt = $o + 24; my $p64 = unpack("v", substr($d, $opt, 2)) == 0x20b;   # PE32+: wider header and thunks
    my $dd = $opt + ($p64 ? 112 : 96); my @sec;
    for my $i (0 .. $nsec - 1) { my $s = $opt + $optsz + 40 * $i; my ($vs, $va, $rs, $ro) = unpack("VVVV", substr($d, $s + 8, 16)); push @sec, [$va, $vs > $rs ? $vs : $rs, $ro] }
    my $off = sub { for (@sec) { return $_[0] - $_->[0] + $_->[2] if $_[0] >= $_->[0] && $_[0] < $_->[0] + $_->[1] } undef };
    my $str = sub { my $p = $off->($_[0]); return "" unless defined $p; substr($d, $p, index($d, "\0", $p) - $p) };
    my (%exp, %imp);
    my ($erva) = unpack("V", substr($d, $dd, 4));
    if ($erva && defined(my $e = $off->($erva))) {
        my ($base, $nf, $nn, $af, $an, $ao) = unpack("VVVVVV", substr($d, $e + 16, 24));
        for my $i (0 .. $nn - 1) { $exp{$str->(unpack("V", substr($d, $off->($an) + 4 * $i, 4)))} = 1 }
        for my $i (0 .. $nf - 1) { $exp{"#" . ($base + $i)} = 1 if unpack("V", substr($d, $off->($af) + 4 * $i, 4)) }
    }
    for my $dir ([$dd + 8, 20, 12, 0, 16], $static ? () : [$dd + 13 * 8, 32, 4, 16, 12]) {
        my ($at, $len, $nameo, $into, $iato) = @$dir;
        my ($irva) = unpack("V", substr($d, $at, 4)); next unless $irva; my $p = $off->($irva); next unless defined $p;
        for (;; $p += $len) {
            my $nrva = unpack("V", substr($d, $p + $nameo, 4)); last unless $nrva;
            my $dll = lc $str->($nrva); my $t = unpack("V", substr($d, $p + $into, 4)) || unpack("V", substr($d, $p + $iato, 4));
            my $q = $off->($t); $imp{$dll} ||= {}; next unless defined $q;
            for (;; $q += ($p64 ? 8 : 4)) { my ($x, $xh) = unpack("VV", substr($d, $q, 8)); $xh = 0 unless $p64; last unless $x || $xh; $imp{$dll}{($p64 ? $xh : $x) & 0x80000000 ? "#" . ($x & 0xffff) : $str->($x + 2)} = 1 }
        }
    }
    return (\%exp, \%imp);
}
my (%cache, %seen);
while (defined(my $i = shift @imgs)) {
    next if $seen{lc $i}++;
    my $f = $file{lc $i} or do { print "$i\tnot built\n" unless $list; next };
    if ($list) { print "$f\n" }
    my (undef, $imp) = pe($f); my @bad;
    push @imgs, grep { $file{$_} } sort keys %$imp if $rec;
    for my $dll (sort keys %$imp) {
        my $df = $file{$dll} or do { push @bad, "$dll (not there)"; next };
        $cache{$dll} //= (pe($df))[0];
        my @m = sort grep { !$cache{$dll}{$_} } keys %{$imp->{$dll}};
        push @bad, "$dll: @m" if @m;
    }
    print "$i\t", (@bad ? "MISSING " . join("; ", @bad) : "all imports there (" . join(" ", sort keys %$imp) . ")"), "\n" unless $list;
}
