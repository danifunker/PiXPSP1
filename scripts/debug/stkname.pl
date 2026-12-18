#!/usr/bin/perl
# stkname.pl GDBOUT KERNELMAP IMAGEDIR: the words of a stack dump (x/gx lines) that point into a loaded module
# ("MOD base size u\"name\"" lines of the same output), each named by the module's link map.
use strict; my ($out, $kmap, $img) = @ARGV; open F, $out or die; my (@mods, @st);
while (<F>) { if (/^MOD ([0-9a-f]+) ([0-9a-f]+) .*u"([^"]+)"/) { push @mods, [hex $1, hex $2, lc $3] } elsif (/^(0x[0-9a-f]+)\S*:\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)/) { push @st, [hex($1), hex $2], [hex($1) + 8, hex $3] } }
my %sym; my @maps = glob("$img/*.map");
sub syms { my $m = shift; return $sym{$m} if $sym{$m}; (my $stem = $m) =~ s/\.\w+$//; my $f = $m =~ /^ntoskrnl|^ntkrnl/ ? $kmap : (grep { lc($_) =~ m{/\Q$stem\E\.map$} } @maps)[0];
    my (@s, $base); if ($f && open my $h, "<", $f) { while (<$h>) { $base = hex $1 if /Preferred load address is ([0-9a-f]+)/i; push @s, [hex $2, $1] if /^\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s+f\s/ } }
    @s = sort { $a->[0] <=> $b->[0] } @s; $sym{$m} = [$base, \@s] }
for my $e (@st) { my ($ad, $v) = @$e; for my $m (@mods) { next unless $v >= $m->[0] && $v < $m->[0] + $m->[1]; my ($base, $s) = @{ syms($m->[2]) }; my ($n, $o) = ("?", $v - $m->[0]);
    if ($base) { my $rel = $v - $m->[0] + $base; for (@$s) { last if $_->[0] > $rel; $n = $_->[1]; $o = $rel - $_->[0] } } printf "%x: %s!%s+0x%x\n", $ad, $m->[2], $n, $o; last } }
