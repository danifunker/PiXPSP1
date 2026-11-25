#!/usr/bin/perl
# xpfatfit.pl VOLUME SECTORS: a FAT32 volume made larger than the image it goes into (its file allocation
# tables long enough for the largest card, build/make-xpsetupcard.sh) is given the sector count of the
# partition of the image: in its boot sector and the copy of it, with the free cluster count of its FSInfo
# sectors set to unknown. The firmware gives it the size of the card at the first start (arcfw/arm/sdcard.c,
# SdGrowVolume). Fails if a file has a cluster beyond the new end.
use strict; use warnings;
my ($vol, $sectors) = @ARGV;
die "usage: xpfatfit.pl VOLUME SECTORS\n" unless defined $sectors;
open(my $f, "+<:raw", $vol) or die "xpfatfit: $vol: $!\n";
sub rd { my ($o, $n) = @_; seek($f, $o, 0); read($f, my $b, $n) == $n or die "xpfatfit: read at $o\n"; $b }
sub wr { my ($o, $b) = @_; seek($f, $o, 0); print $f $b or die "xpfatfit: write at $o\n" }
my $bs = rd(0, 512);
die "xpfatfit: not a FAT32 boot sector\n" unless unpack("v", substr($bs, 510, 2)) == 0xAA55 && unpack("v", substr($bs, 0x16, 2)) == 0;
my ($spc, $rsvd, $nfat) = unpack("C v C", substr($bs, 0x0D, 4));
my ($total, $fatsz) = unpack("V V", substr($bs, 0x20, 8));
my ($info, $backup) = unpack("v v", substr($bs, 0x30, 4));
my $first = $rsvd + $nfat * $fatsz;
die "xpfatfit: $sectors sectors do not hold the tables ($first sectors)\n" if $sectors <= $first || $sectors > $total;
my $clusters = int(($sectors - $first) / $spc);
# (no entry of the first table in use at or beyond the new end)
my ($pos, $end, $last) = ($rsvd * 512, $rsvd * 512 + $fatsz * 512, 1);
for (my $o = $pos; $o < $end; $o += 1 << 20) {
    my $n = $end - $o < 1 << 20 ? $end - $o : 1 << 20;
    my $b = rd($o, $n);
    next unless $b =~ /[^\0]/;
    my @e = unpack("V*", $b);
    for my $i (reverse 0 .. $#e) { if ($e[$i] & 0x0FFFFFFF) { $last = ($o - $pos) / 4 + $i; last } }
}
die "xpfatfit: cluster $last is in use, beyond the $clusters clusters of the image\n" if $last >= $clusters + 2;
for my $s (0, $backup) {
    next if $s == 0 && $s != 0; my $b = rd($s * 512, 512);
    next unless unpack("v", substr($b, 510, 2)) == 0xAA55;
    substr($b, 0x20, 4) = pack("V", $sectors); wr($s * 512, $b);
    last if $backup == 0;
}
for my $s ($info, $backup + $info) {
    next if $info == 0; my $b = rd($s * 512, 512);
    next unless unpack("V", substr($b, 0, 4)) == 0x41615252;
    substr($b, 488, 4) = pack("V", 0xFFFFFFFF); wr($s * 512, $b);
    last if $backup == 0;
}
close $f;
printf "   FAT32: %d KB clusters, tables for %d GB, %d of %d clusters of the image in use\n", $spc / 2, int($fatsz * 128 * $spc / 2097152), $last - 1, $clusters;
