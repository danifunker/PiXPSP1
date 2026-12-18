#!/usr/bin/perl
# ksw.pl MAP DUMP [DELTA]: name the words of a kernel stack dump (x/NNgx) that are addresses of the kernel's code
my ($map, $dump, $delta) = @ARGV; $delta = hex($delta // '0x6bee2000'); my @s;
open M, '<', $map or die; while (<M>) { push @s, [hex $2, $1] if /^\s*0001:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s/ } @s = sort { $a->[0] <=> $b->[0] } @s;
open F, '<', $dump or die;
while (<F>) { next unless /^0x([0-9a-f]+):\s+(.*)/; my $ad = hex $1; my $i = 0;
  for my $w (split ' ', $2) { my $v = hex($w) - $delta;
    if ($v >= $s[0][0] && $v < $s[-1][0] + 0x1000) { my ($lo, $hi) = (0, $#s);
      while ($lo < $hi) { my $mid = int(($lo + $hi + 1) / 2); if ($s[$mid][0] <= $v) { $lo = $mid } else { $hi = $mid - 1 } }
      printf "%x: %s+%x\n", $ad + 8 * $i, $s[$lo][1], $v - $s[$lo][0] } $i++ } }
