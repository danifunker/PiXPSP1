#!/usr/bin/perl
# evt.pl FILE.Evt [SOURCE-REGEX]: the records of an event log of NT 5 taken off a disk (mcopy), oldest first:
# time written, type (1 error, 2 warning, 4 information), event id (low 16 bits), source, the strings.
use strict; use Encode; my ($f, $re) = @ARGV; open F, "<:raw", $f or die; local $/; my $d = <F>; close F; my @r;
while ($d =~ /LfLe/g) { my $o = pos($d) - 8; next if $o < 0; my ($len) = unpack "V", substr $d, $o, 4; next if $len < 0x38 || $len > 0x10000 || $o + $len > length $d;
  my ($rec, $tg, $tw, $id, $type, $ns, $cat, $fl, $cl, $so) = unpack "VVVVvvvvVV", substr $d, $o + 8, 32; next unless $rec;
  my $t = substr $d, $o + 0x38, $len - 0x38; my ($src) = $t =~ /^((?:..)*?)\0\0/s; $src = decode("UTF-16LE", $src // "");
  my @s; if ($ns && $so < $len) { my $u = decode("UTF-16LE", substr $d, $o + $so, $len - $so - 4); @s = (split /\0/, $u)[0 .. $ns - 1] }
  push @r, [$rec, $tw, $type, $id & 0xffff, $src, join(" | ", map { s/\s+/ /g; $_ } grep { defined } @s)] }
for (sort { $a->[0] <=> $b->[0] } @r) { next if $re && $_->[4] !~ /$re/i; my @t = gmtime $_->[1];
  printf "%02d-%02d %02d:%02d:%02d  t%d  %5d  %-22s %s\n", $t[4] + 1, $t[3], $t[2], $t[1], $t[0], $_->[2], $_->[3], $_->[4], substr($_->[5], 0, 400) }
