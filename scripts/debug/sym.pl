# sym.pl MAP RVA...: the function of a link map that holds each RVA
my $m = shift; open F, $m or die; my ($base, @s); while (<F>) { $base = hex $1 if /Preferred load address is ([0-9a-f]+)/i; push @s, [hex $2, $1] if /^\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s+f\s/ }
@s = sort { $a->[0] <=> $b->[0] } @s; for my $r (@ARGV) { my $a = hex($r) + $base; my ($n, $o) = ("?", 0); for (@s) { last if $_->[0] > $a; $n = $_->[1]; $o = $a - $_->[0] } printf "%s: %s+0x%x\n", $r, $n, $o }
