#!/usr/bin/perl
# rellibs.pl LIST: the components whose library a component of LIST names by a relative path
# (..\utils\$(O)\utils.lib) and that have no library in the ARM64 tree yet. One per line.
use strict;
my $R = (($ENV{PIXP_REPO} // "$ENV{HOME}/repos/PiXPSP1") . ""); my $X = (($ENV{PIXP_BUILD} // "$ENV{HOME}/pixp-build") . "/XPSP1"); my $L64 = (($ENV{PIXP_BUILD} // "$ENV{HOME}/pixp-build") . "/work64/RASPI/obj/xp/lib");
my @list = grep { /\S/ } map { chomp; (split ' ')[0] } do { open my $h, '<', $ARGV[0] or die; <$h> };
sub ci { my ($root, $rel) = @_; my $p = $root; for my $s (split m{/}, $rel) { next if $s eq ''; opendir my $d, $p or return undef;
    my @e = readdir $d; closedir $d; my ($m) = grep { $_ eq $s } @e; ($m) = grep { lc $_ eq lc $s } @e unless defined $m; return undef unless defined $m; $p .= "/$m" } $p }
sub slurp { my $p = shift; open my $h, '<', $p or return ''; local $/; my $t = <$h>; $t =~ s/\\\r?\n/ /g; $t =~ s/\r//g; $t }
my %seen;
for my $c (@list) {
    my $t = '';
    for my $root ("$R/ported", $X) { my $d = ci($root, $c) or next; $t .= slurp("$d/sources") . "\n";
        for my $up ('..', '../..') { my $i = "$d/$up/sources.inc"; $t .= slurp($i) . "\n" if -f $i } }
    while ($t =~ /((?:\.\.?\\)+[^\s;]*?)\\(?:\$\(O\)|obj\\\$\([A-Z_0-9]+\)|\*)\\[^\s\;]+\.lib/gi) {
        (my $e = $1) =~ tr{\\}{/}; my @p = split m{/}, $c;
        for my $s (split m{/}, $e) { next if $s eq '' || $s eq '.'; if ($s eq '..') { pop @p } else { push @p, $s } }
        my $d = lc join '/', @p; next if $seen{$d}++;
        my $q = ci($X, $d) // ci("$R/ported", $d) or next; next unless grep { -f "$q/$_" } qw(sources SOURCES Sources);
        my $l = ci($L64, $d); if ($l) { my @g = glob("$l/*.lib"); next if @g }
        $q =~ s{^(\Q$X\E|\Q$R\E/ported)/}{}; print "$q\n";
    }
}
