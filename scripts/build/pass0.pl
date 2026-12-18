#!/usr/bin/perl
# pass0.pl LIST: the directories whose $(O) the INCLUDES of the components of LIST name (the headers and stubs
# MIDL and MC make there, ..\idl\$(O)), that have a sources file and are not in LIST themselves. One per line.
use strict;
my $R = (($ENV{PIXP_REPO} // "$ENV{HOME}/repos/PiXPSP1") . ""); my $X = (($ENV{PIXP_BUILD} // "$ENV{HOME}/pixp-build") . "/XPSP1");
my @list = grep { /\S/ } map { chomp; $_ } do { open my $h, '<', $ARGV[0] or die; <$h> };
my %in = map { lc $_ => 1 } @list;
sub ci { # the path as the tree spells it, or undef
    my ($root, $rel) = @_; my $p = $root;
    for my $s (split m{/}, $rel) {
        next if $s eq '';
        opendir my $d, $p or return undef; my @e = readdir $d; closedir $d; my ($m) = grep { $_ eq $s } @e; ($m) = grep { lc $_ eq lc $s } @e unless defined $m;
        return undef unless defined $m; $p .= "/$m";
    }
    return $p;
}
sub slurp { my $p = shift; open my $h, '<', $p or return ''; local $/; my $t = <$h>; $t =~ s/\\\r?\n/ /g; $t =~ s/\r//g; return $t; }
my %seen;
for my $c (@list) {
    my $t = '';
    for my $root ("$R/ported", $X) {
        my $d = ci($root, $c) or next;
        $t .= slurp("$d/sources") . "\n";
        for my $up ('..', '../..') { my $i = "$d/$up/sources.inc"; $t .= slurp($i) . "\n" if -f $i; }
    }
    my ($proj) = $c =~ m{^([^/]+)};
    while ($t =~ /^\s*(?:INCLUDES|[A-Z_]*INC[A-Z_]*)\s*=\s*(.*)$/mg) {
        for my $e (split /;/, $1) {
            $e =~ s/^\s+|\s+$//g; next unless $e =~ /\$\(O\)|\bobj\b/i;
            $e =~ s/\\/\//g; $e =~ s{/(\$\(O\)|obj(/\$\([A-Z_0-9]+\))?)(/.*)?$}{}i;
            $e =~ s/\$\(PROJECT_ROOT\)/\/$proj/ig; $e =~ s/\$\(([A-Z]+)_ROOT\)/"\/" . lc $1/ieg if $e =~ /^\$\((BASE|DS|NET|COM|SHELL|ADMIN|WINDOWS|INETCORE|TERMSRV|PRINTSCAN|ENDUSER|MULTIMEDIA|SDKTOOLS|DRIVERS)_ROOT\)/i;
            $e =~ s/\$\(BASEDIR\)|\$\(NTMAKEENV\)\/\.\./\//ig;
            next if $e =~ /\$\(/;
            my @p = $e =~ m{^/} ? () : split m{/}, $c;
            for my $s (split m{/}, $e) { next if $s eq '' || $s eq '.'; if ($s eq '..') { pop @p } else { push @p, $s } }
            my $d = lc join '/', @p; next if $d eq lc $c || $in{$d} || $seen{$d};
            my $has = 0; for my $root ("$R/ported", $X) { my $q = ci($root, $d); $has = 1 if $q && grep { -f "$q/$_" } qw(sources SOURCES Sources); }
            next unless $has; $seen{$d} = 1;
            my $q = ci($X, $d) // ci("$R/ported", $d); $q =~ s{^(\Q$X\E|\Q$R\E/ported)/}{}; print "$q\t$c\n";
        }
    }
}
