#!/usr/bin/perl
# uname.pl DUMP IMAGEDIR: the words of a gdb memory dump (x/gx lines) that point into a user mode image at its
# preferred base (as DLLs load on the test disk), each named by the image's link map. The bases are read from
# the images' headers.
use strict; my ($out, $img) = @ARGV; my @im;
opendir my $d, $img or die; for my $f (readdir $d) { next unless $f =~ /\.(dll|exe|cpl|ocx|ax|drv|acm|tsp|ime|scr)$/i; open my $h, "<:raw", "$img/$f" or next; read $h, my $b, 4096; close $h;
    my $pe = unpack "V", substr($b, 0x3c, 4); next if $pe > 3000 || substr($b, $pe, 4) ne "PE\0\0"; my $magic = unpack "v", substr($b, $pe + 24, 2); next unless $magic == 0x20b;
    my ($base) = unpack "Q", substr($b, $pe + 24 + 24, 8); my $size = unpack "V", substr($b, $pe + 24 + 56, 4); push @im, [$base, $size, $f] }
my %sym; sub syms { my $f = shift; return $sym{$f} if $sym{$f}; (my $m = $f) =~ s/\.\w+$/.map/; my @s; my $pb;
    if (open my $h, "<", "$img/$m") { while (<$h>) { $pb = hex $1 if /Preferred load address is ([0-9a-f]+)/i; push @s, [hex $2, $1] if /^\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s+f\s/ } }
    @s = sort { $a->[0] <=> $b->[0] } @s; $sym{$f} = \@s }
open F, $out or die; my $sec = "";
while (<F>) { $sec = $1 if /^(TRAPFRAME|USERSTACK)/; next unless /^(0x[0-9a-f]+)\S*:\s+(0x[0-9a-f]+)(?:\s+(0x[0-9a-f]+))?/; my @w = ([hex $1, hex $2]); push @w, [hex($1) + 8, hex $3] if defined $3;
    for my $e (@w) { my ($ad, $v) = @$e; next if $v < 0x10000; for my $i (@im) { next unless $v >= $i->[0] && $v < $i->[0] + $i->[1]; my $s = syms($i->[2]); my ($n, $o) = ("?", $v - $i->[0]); for (@$s) { last if $_->[0] > $v; $n = $_->[1]; $o = $v - $_->[0] } printf "%s %x: %s!%s+0x%x\n", $sec, $ad, $i->[2], $n, $o; last } } }
