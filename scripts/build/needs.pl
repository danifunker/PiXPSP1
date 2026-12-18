#!/usr/bin/perl
# needs.pl LIST: the components that would make the libraries the builds of LIST's components still lack
# ("not built yet: x.lib" in out/COMPONENT.out), found in turn by: the path the log gives beside the name,
# the place the library has in the 32-bit build's obj/xp/lib (a component's own directory), and for an import
# library at the top of that tree the component whose TARGETNAME it is (obj/xp/scan/targets.txt).
# Prints "COMPONENT" lines for full builds and "COMPONENT IMPLIB=1" for import libraries of DLLs that are not
# wanted themselves; names nothing resolves go to stderr. Components already in LIST with a library are left out.
use strict;
my $SP = ($ENV{PIXP_LOGS} // "$ENV{HOME}/pixp-build/logs") . '/build/arm64'; my $R = (($ENV{PIXP_REPO} // "$ENV{HOME}/repos/PiXPSP1") . "");
my $B32 = $ENV{PIXP_OBJ32} // ((($ENV{PIXP_BUILD} // "$ENV{HOME}/pixp-build")) . '/work/RASPI/obj/xp'); my $L64 = (($ENV{PIXP_BUILD} // "$ENV{HOME}/pixp-build") . "/work64/RASPI/obj/xp/lib");
my @list = grep { /\S/ } map { chomp; $_ } do { open my $h, '<', $ARGV[0] or die; <$h> };
my @all = grep { /\S/ } map { chomp; $_ } do { open my $h, '<', "$R/build/xp-components.lst" or die; <$h> };
my %all = map { lc $_ => $_ } @all; my %in = map { lc $_ => 1 } @list;
my (%byname, %place);
if (open my $t, '<', "$B32/scan/targets.txt") { while (<$t>) { chomp; my ($c, @f) = split /\t/; my %f = map { /^(\w+)=(.*)/ ? ($1, $2) : () } @f;
    push @{ $byname{lc($f{TARGETNAME} // '')} }, [$c, $f{TARGETTYPE} // ''] } }
if (open my $f, '-|', 'find', "$B32/lib", '-name', '*.lib') { while (<$f>) { chomp; (my $p = $_) =~ s{^\Q$B32\E/lib/}{};
    my ($d, $n) = $p =~ m{^(?:(.*)/)?([^/]+)\.lib$}i; push @{ $place{lc $n} }, $d // '' } }
my (%want, %unknown);
for my $c (@list) {
    (my $o = $c) =~ tr{/}{_}; open my $h, '<', "$SP/$o.out" or next;
    while (<$h>) {
        next unless /^\s+not built yet: (\S+?)\.lib(?: \((.*)\))?/i; my ($n, $hint) = (lc $1, $2);
        { my @g = glob("$L64/*/$n.lib"); next if -e "$L64/$n.lib" || @g }
        my @cand;
        if (defined $hint) { (my $p = lc $hint) =~ tr{\\}{/}; push @cand, grep { $_ eq $p || index($_, "$p/") == 0 } sort keys %all; }
        push @cand, map { lc } grep { $_ ne '' && exists $all{lc $_} } @{ $place{$n} || [] };
        my ($full) = grep { exists $all{$_} } @cand;
        if (defined $full) { $want{$all{$full}} //= ''; next }
        my @t = grep { exists $all{lc $_->[0]} } @{ $byname{$n} || [] };
        @t = @{ $byname{$n} || [] } unless @t;
        if (@t) { my ($c2, $ty) = @{ $t[0] }; my $name = $all{lc $c2} // $c2;
            $want{$name} //= ($ty =~ /DYNLINK|PROGRAM|DRIVER/ && !$in{lc $name}) ? ' IMPLIB=1' : ''; next }
        $unknown{$n}{$c} = 1;
    }
}
for my $c (sort keys %want) { { my @g = glob("$L64/$c/*.lib"); next if $in{lc $c} && $want{$c} eq "" && @g } print "$c$want{$c}\n" }
print STDERR "nothing makes $_.lib (", join(' ', (sort keys %{ $unknown{$_} })[0 .. 1]), ")\n" for sort keys %unknown;
