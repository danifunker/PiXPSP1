#!/usr/bin/perl
# xpdef64.pl MAP DEF: an export list that names C++ functions and data by the decorated names of a 32-bit
# compiler (the lists the tree keeps for x86, the port's for ARM), for a 64-bit build: each such name that
# the image does not define is replaced by the name the image has for the same thing, taken from the map of
# its last link (as tools/xpdefdeco.pl takes the decorated names of undecorated exports). A 64-bit name is
# the 32-bit one with an E (__ptr64) after every pointer, reference and member function qualifier, so the
# two are compared with those letters left out. Where a type itself differs between the two (a size_t, an
# INT_PTR) the names do not match this way and the entry stays as it is; those are listed on stderr.
# The first build of such a DLL has no map yet: its exports are right from the second on.
use strict;
my ($map, $def) = @ARGV;
open(my $m, '<', $map) or exit 0;
my (%pub, %key);
sub key { my $s = shift; $s =~ s/(?<=[PQRSA])E(?=[A-D])//g; $s =~ s/(\@\@[A-Z])E(?=[A-D])/$1/; $s }
while (<$m>) {
    next unless /^ [0-9a-f]{4}:[0-9a-f]{8}\s+(\?\S+)\s+[0-9a-f]{16}\s/;
    $pub{$1} = 1; push @{ $key{ key($1) } }, $1;
}
exit 0 unless %pub;
open(my $d, '<', $def) or die "$def: $!\n"; my @l = <$d>; close $d;
my ($in, $n, @no) = (0, 0);
for (@l) {
    $in = 1, next if /^\s*EXPORTS\b/i;
    next unless $in && /^(\s*)(\?[^\s=]+)(.*)$/s;
    my ($lead, $name, $rest) = ($1, $2, $3);
    next if $pub{$name};
    my $c = $key{ key($name) };
    if ($c && @$c == 1) { $_ = "$lead$c->[0]$rest"; $n++ } else { push @no, $name }
}
if ($n) { open($d, '>', $def) or die "$def: $!\n"; print $d @l; close $d }
print STDERR "xpdef64: $n names of the export list changed to those of the image" . (@no ? ", " . scalar(@no) . " without a counterpart (" . join(" ", @no[0 .. ($#no < 3 ? $#no : 3)]) . ")" : "") . "\n" if $n || @no;
