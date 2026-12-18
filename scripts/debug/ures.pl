# ures.pl DUMP MAP...: name the words of a stack dump that fall in the images of the maps (at their preferred bases)
use strict; my $dump = shift; my @s;
for my $m (@ARGV) { open my $h, '<', $m or next; (my $n = $m) =~ s{.*/|\.map$}{}g;
  while (<$h>) { push @s, [hex $2, "$n!$1"] if /^\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s+f/ } }
@s = sort { $a->[0] <=> $b->[0] } @s;
open my $d, '<', $dump or die;
while (<$d>) { if (/^WAIT70/) { print; next } next unless /^0x([0-9a-f]+):\s+(.*)/; my $ad = hex $1; my $i = 0;
  for my $w (split ' ', $2) { my $v = hex $w; if ($v >= $s[0][0] && $v <= $s[-1][0] + 0x10000) { my ($lo, $hi) = (0, $#s);
      while ($lo < $hi) { my $mid = int(($lo + $hi + 1) / 2); if ($s[$mid][0] <= $v) { $lo = $mid } else { $hi = $mid - 1 } }
      printf "  %x: %s+%x\n", $ad + 8 * $i, $s[$lo][1], $v - $s[$lo][0] if $v - $s[$lo][0] < 0x4000 } $i++ } }
