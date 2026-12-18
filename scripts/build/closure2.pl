#!/usr/bin/perl
# closure2.pl TARGET...: the components of build/xp-components.lst that the target components need, by the
# libraries their sources files name (TARGETLIBS, LINKLIBS and the like: every x.lib token), each resolved to the
# component whose TARGETNAME it is; printed in the order of the list. Names nothing makes go to stderr.
use strict;
my $R = (($ENV{PIXP_REPO} // "$ENV{HOME}/repos/PiXPSP1") . ""); my $X = (($ENV{PIXP_BUILD} // "$ENV{HOME}/pixp-build") . "/XPSP1");
my @list = grep { /\S/ } map { chomp; $_ } do { open my $h, '<', "$R/build/xp-components.lst" or die; <$h> };
my %pos; $pos{lc $list[$_]} //= $_ for 0..$#list;
# every directory of the trees that has a sources file, by its lower case path
my %dir;
for my $root ($X, "$R/ported") {
    open my $f, '-|', 'find', "$root/", '-iname', 'sources*', '-type', 'f' or die;
    while (<$f>) { chomp; my $p = $_; (my $d = $p) =~ s{/[^/]+$}{}; (my $rel = $d) =~ s{^\Q$root\E/?}{}; push @{$dir{lc $rel}}, $p; }
}
sub text { # the sources text of a component: its own directory's files and the parent's sources.inc
    my $c = lc shift; my $t = '';
    for my $d ($c, ($c =~ m{^(.*)/[^/]+$} ? $1 : ())) {
        for my $p (@{$dir{$d} || []}) { next if $d ne $c && $p !~ /sources\.inc$/i; open my $h, '<', $p or next; local $/; $t .= <$h> . "\n"; }
    }
    $t =~ s/\\\r?\n/ /g; return $t;
}
my (%name, %text);
for my $c (@list) {
    my $t = $text{lc $c} = text($c);
    while ($t =~ /^\s*TARGETNAME\s*=\s*(\S+)/mg) { my $n = lc $1; $n =~ s/\$\(.*?\)//g; $name{$n} //= $c if length $n; }
}
# private import libraries and other names that are not a TARGETNAME
my %extra = (kernl32p => 'base/win32/client/daytona', user32p => 'windows/core/ntuser/client/daytona',
             gdi32p => 'windows/core/ntgdi/client/daytona', ntdllp => 'base/ntdll/daytona');
my (%need, %missing); my @todo = @ARGV;
while (defined(my $c = shift @todo)) {
    next if $need{lc $c}++;
    my $t = $text{lc $c} // text($c);
    while ($t =~ /([A-Za-z0-9_\-]+)\.lib\b/g) {
        my $n = lc $1; my $d = $name{$n} // $extra{$n};
        if (!defined $d) { $missing{$n}{$c} = 1; next; }
        push @todo, $d unless $need{lc $d};
    }
}
print "$_\n" for grep { $need{lc $_} } @list;
for my $t (@ARGV) { print "$t\n" unless exists $pos{lc $t}; }
print STDERR "no component makes $_.lib (", join(' ', (sort keys %{$missing{$_}})[0..2]), ")\n" for sort keys %missing;
