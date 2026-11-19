#!/usr/bin/perl
# xpdefdeco.pl MAP DEF: in DEF (edited in place), an export by ordinal alone (NONAME) whose name is
# that of a C++ function is given the decorated name the image's link map has for it:
# GetTemplateInfoFromHandle @550 NONAME of shlwapi, ?GetTemplateInfoFromHandle@@YAJPAXPAEPAK@Z.
# XP's librarian finds that name itself, in the objects of the DLL it is given with the .def; the
# port makes import libraries before the objects (build/make-xplib.sh), so it takes it from the map
# of the image's last link. What imports the function names it decorated, and the ordinal is all the
# loader uses.
use strict;
my ($map, $def) = @ARGV;
my (%pub, %deco);
open(my $m, '<', $map) or exit 0;
while (<$m>) {
    next unless /^ [0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+[0-9a-f]{8}\s/;
    my $s = $1; $pub{$s} = 1;
    push @{$deco{$1}}, $s if $s =~ /^\?([A-Za-z_]\w*)\@\@Y/;
}
open(my $d, '<', $def) or die "$def: $!\n"; my @l = <$d>; close $d;
my ($in, $n) = (0, 0);
for (@l) {
    $in = 1 if /^\s*EXPORTS\b/i;
    next unless $in && /^(\s*)([A-Za-z_]\w*)(\s+\@\s*\d+\s+NONAME\b.*)$/s;
    my ($sp, $name, $rest) = ($1, $2, $3);
    next if $pub{$name} || !$deco{$name} || @{$deco{$name}} != 1;
    $_ = "$sp$deco{$name}[0]$rest"; $n++;
}
if ($n) { open($d, '>', $def) or die "$def: $!\n"; print $d @l; close $d }
