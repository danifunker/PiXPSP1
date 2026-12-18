# bls.pl IMAGE MAP START END: the bl instructions of a range of a PE32+ ARM64 image, with their targets named by the map
use strict; my ($img, $map, $s, $e) = @ARGV; $s = hex $s; $e = hex $e;
open my $h, '<:raw', $img or die; local $/; my $d = <$h>; close $h;
my $pe = unpack 'V', substr $d, 0x3c, 4; my $ns = unpack 'v', substr $d, $pe + 6, 2; my $os = unpack 'v', substr $d, $pe + 20, 2;
my $base = unpack 'Q<', substr $d, $pe + 24 + 24, 8; my $st = $pe + 24 + $os;
my %n; open my $m, '<', $map or die; local $/ = "\n"; while (<$m>) { $n{hex $2} //= $1 if /^\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s/ } close $m;
for my $i (0 .. $ns - 1) { my ($vs, $va, $rs, $ro) = unpack 'VVVV', substr $d, $st + 40 * $i + 8, 16;
  for (my $a = $s; $a < $e; $a += 4) { my $r = $a - $base; next unless $r >= $va && $r < $va + $rs;
    my $w = unpack 'V', substr $d, $ro + $r - $va, 4;
    if (($w >> 26) == 0x25) { my $o = $w & 0x3ffffff; $o -= 0x4000000 if $o & 0x2000000; my $t = $a + 4 * $o; printf "%x: bl %x %s\n", $a, $t, $n{$t} // '' }
    elsif (($w & 0xfffffc1f) == 0xd63f0000) { printf "%x: blr x%d\n", $a, ($w >> 5) & 31 }
    elsif ($w == 0xd65f03c0) { printf "%x: ret\n", $a } } }
