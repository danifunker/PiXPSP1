#!/usr/bin/perl
# Compare the images the port builds with those of the XP SP1 CD, as a reference for what each must
# offer: the names (and ordinals) a module exports, which the port's must all have, and the DLLs and
# functions it imports. The CD's images are x86 and only read here (their headers and tables), never
# put on a card.
#   xpcompare.pl [-v] IMAGEDIR REFDIR MODULE...    (MODULE: kernel32.dll; "all": each image of IMAGEDIR
#                                                   that REFDIR has)
#   -v: the names, not only the counts
# One line for each module: exports of the reference, of the port, missing in the port; the DLLs the
# reference imports that the port does not, and the other way.
use strict; use warnings;
my $v = (@ARGV && $ARGV[0] eq "-v") ? shift : 0;
my ($img, $ref, @mods) = @ARGV;
die "usage: xpcompare.pl [-v] IMAGEDIR REFDIR MODULE...|all\n" unless @mods;

sub ls { my ($d) = @_; opendir(my $h, $d) or die "$d: $!\n"; my %f = map { lc $_ => "$d/$_" } grep { -f "$d/$_" } readdir $h; \%f }
my ($I, $R) = (ls($img), ls($ref));
@mods = sort grep { /\.(dll|exe|sys|drv|cpl|ocx|ax)$/ && $R->{$_} } keys %$I if $mods[0] eq "all";

# the exports (name => ordinal, "#ordinal" for one without a name) and imports (dll => {name}) of a PE image
sub pe {
    my ($f) = @_;
    open(my $h, "<:raw", $f) or return; local $/; my $d = <$h>; close $h;
    return unless substr($d, 0, 2) eq "MZ";
    my $o = unpack("V", substr($d, 0x3c, 4)); return unless substr($d, $o, 4) eq "PE\0\0";
    my ($nsec, $optsz) = (unpack("v", substr($d, $o + 6, 2)), unpack("v", substr($d, $o + 20, 2)));
    my $opt = $o + 24; my $pe32p = unpack("v", substr($d, $opt, 2)) == 0x20b;
    my $dd = $opt + ($pe32p ? 112 : 96);
    my @sec;
    for my $i (0 .. $nsec - 1) { my $s = $opt + $optsz + 40 * $i;
        my ($vs, $va, $rs, $ro) = unpack("VVVV", substr($d, $s + 8, 16)); push @sec, [$va, $vs > $rs ? $vs : $rs, $ro] }
    my $off = sub { my ($rva) = @_; for (@sec) { return $rva - $_->[0] + $_->[2] if $rva >= $_->[0] && $rva < $_->[0] + $_->[1] } undef };
    my $str = sub { my $p = $off->($_[0]); return "" unless defined $p; my $e = index($d, "\0", $p); substr($d, $p, $e - $p) };
    my (%exp, %imp);
    my ($erva, $esz) = unpack("VV", substr($d, $dd, 8));
    if ($erva && defined(my $e = $off->($erva))) {
        my ($base, $nf, $nn, $af, $an, $ao) = unpack("VVVVVV", substr($d, $e + 16, 24));
        my %named;
        for my $i (0 .. $nn - 1) {
            my $n = $str->(unpack("V", substr($d, $off->($an) + 4 * $i, 4)));
            my $x = unpack("v", substr($d, $off->($ao) + 2 * $i, 2));
            $exp{$n} = $base + $x; $named{$x} = 1;
        }
        for my $i (0 .. $nf - 1) { next if $named{$i}; next unless unpack("V", substr($d, $off->($af) + 4 * $i, 4)); $exp{"#" . ($base + $i)} = $base + $i }
    }
    for my $dir ([$dd + 8, 20, 12, 0, 16], [$dd + 13 * 8, 32, 4, 16, 12]) {       # imports, delay imports
        my ($at, $len, $nameo, $into, $iato) = @$dir;
        my ($irva) = unpack("V", substr($d, $at, 4)); next unless $irva; my $p = $off->($irva); next unless defined $p;
        for (;; $p += $len) {
            my $nrva = unpack("V", substr($d, $p + $nameo, 4)); last unless $nrva;
            my $dll = lc $str->($nrva); my $t = unpack("V", substr($d, $p + $into, 4)) || unpack("V", substr($d, $p + $iato, 4));
            my $q = $off->($t); $imp{$dll} ||= {}; next unless defined $q;
            for (;; $q += 4) { my $x = unpack("V", substr($d, $q, 4)); last unless $x;
                $imp{$dll}{$x & 0x80000000 ? "#" . ($x & 0xffff) : $str->($x + 2)} = 1 }
        }
    }
    return (\%exp, \%imp);
}

for my $m (@mods) {
    $m = lc $m;
    my ($re, $ri) = $R->{$m} ? pe($R->{$m}) : ();
    my ($oe, $oi) = $I->{$m} ? pe($I->{$m}) : ();
    if (!$re) { print "$m\tno reference\n"; next }
    if (!$oe) { printf "%s\tNOT BUILT (the reference exports %d, imports %s)\n", $m, scalar(keys %$re), join(" ", sort keys %$ri); next }
    # (a name the reference exports, in the port by its name; one of no name, by its ordinal)
    my @miss = sort grep { !exists $oe->{$_} } keys %$re;
    my @ord = sort grep { !/^#/ && exists $oe->{$_} && $oe->{$_} != $re->{$_} } keys %$re;
    my @dl = sort grep { !$oi->{$_} } keys %$ri;
    my @dx = sort grep { !$ri->{$_} } keys %$oi;
    (my $u = $I->{$m}) =~ s/\.[^.]*$/.unresolved/; my $un = 0;
    if (open(my $h, "<", $u)) { local $/; $un = () = (<$h> // "") =~ /\S+/g }
    printf "%s\texports %d/%d, %d missing%s; unresolved %d%s%s\n", $m, scalar(keys %$oe), scalar(keys %$re), scalar @miss,
        (@ord ? ", " . @ord . " at other ordinals" : ""), $un,
        (@dl ? "; does not import: @dl" : ""), (@dx ? "; imports besides: @dx" : "");
    if ($v) {
        print "    missing exports: @miss\n" if @miss;
        for my $dll (sort keys %$ri) { next unless $oi->{$dll};
            my @f = sort grep { !$oi->{$dll}{$_} } keys %{$ri->{$dll}};
            print "    of $dll the reference alone calls: @f\n" if @f }
    }
}
