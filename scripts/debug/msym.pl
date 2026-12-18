# msym.pl MAP LOADBASE ADDR...: name addresses of a module loaded at LOADBASE by its link map
use strict; my ($m, $lb, @a) = @ARGV; open my $h, '<', $m or die; my (@s, $base);
while (<$h>) { $base = hex $1 if /Preferred load address is ([0-9a-f]+)/i; push @s, [hex $2, $1] if /^\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s+f\s/ }
@s = sort { $a->[0] <=> $b->[0] } @s;
for my $x (@a) { my $v = hex($x) - hex($lb) + $base; next if $v < $s[0][0] || $v > $s[-1][0] + 0x4000; my $b; for (@s) { last if $_->[0] > $v; $b = $_ } printf "%s %s+%x\n", $x, $b->[1], $v - $b->[0] }
