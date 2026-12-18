#!/usr/bin/perl
# ksym.pl MAP SYMBOL RUNTIMEADDRESS ADDRESS...: name addresses of a run of an image, given where SYMBOL was
my ($map, $sym, $at, @a) = @ARGV; my (@s, $v);
open my $h, '<', $map or die; while (<$h>) { if (/^\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s/) { push @s, [hex $2, $1]; $v = hex $2 if $1 eq $sym; } } close $h;
@s = sort { $a->[0] <=> $b->[0] } @s; my $d = hex($at) - $v;
for my $x (@a) { if ($x !~ /^0x/) { my ($e) = grep { $_->[1] eq $x } @s; printf "%s 0x%x\n", $x, $e->[0] + $d if $e; next }
  my $t = hex($x) - $d; my $best; for (@s) { last if $_->[0] > $t; $best = $_ } printf "%s  %s+0x%x\n", $x, $best ? $best->[1] : '?', $best ? $t - $best->[0] : 0; }
