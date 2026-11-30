#!/usr/bin/perl
# xpfipsmac.pl IMAGE: writes into fips.sys the MAC of its own file, which the driver checks when it
# starts (ds\win32\ntcrypto\fips\selfmac.c, SelfMACCheck; a mismatch is STATUS_IMAGE_CHECKSUM_MISMATCH,
# the driver does not load, and ipsec.sys, which takes its ciphers from fips.sys, refuses every request
# with STATUS_CRYPTO_SYSTEM_INVALID: the IPSEC Services ended with 0x80090337). The XP build does this
# after the link with macutil.exe (fips\macutil), a program for the build machine; this is that step.
#
# The image has the string "COOL MAC            " (20 characters and its NUL, in 24 bytes), over which
# the driver lays
#     ULONG CoolMac[2]; ULONG dwMACStructOffset; UCHAR rgbMac[8]; ULONG dwImageCheckSumOffset;
# The MAC is DES in CBC mode, key 01 23 45 67 89 AB CD EF, initial vector zero, over the file without
# the four bytes of the optional header's CheckSum and without these 24 bytes; the last block is the
# MAC, and bytes left over at the end that do not fill a block are not in it (MACBytes never pads).
# The CheckSum of the header is computed again afterwards (text setup and the loader verify it).
use strict;
my ($img) = @ARGV; die "usage: xpfipsmac.pl IMAGE\n" unless defined $img;
open my $f, "<:raw", $img or die "xpfipsmac: $img: $!\n"; my $d = do { local $/; <$f> }; close $f;

my $mark = "COOL MAC            ";
my $mo = index $d, "COOL MAC";
die "xpfipsmac: $img: no MAC structure\n" if $mo < 0;
die "xpfipsmac: $img: more than one MAC structure\n" if index($d, "COOL MAC", $mo + 1) >= 0;
my $pe = unpack "V", substr $d, 0x3c, 4;
die "xpfipsmac: $img: not an image\n" unless substr($d, $pe, 4) eq "PE\0\0";
my $ck = $pe + 24 + 64;

# DES (FIPS 46-3), on lists of bits; the tables are the standard's.
my @IP = (58,50,42,34,26,18,10,2,60,52,44,36,28,20,12,4,62,54,46,38,30,22,14,6,64,56,48,40,32,24,16,8,
          57,49,41,33,25,17,9,1,59,51,43,35,27,19,11,3,61,53,45,37,29,21,13,5,63,55,47,39,31,23,15,7);
my @FP = (40,8,48,16,56,24,64,32,39,7,47,15,55,23,63,31,38,6,46,14,54,22,62,30,37,5,45,13,53,21,61,29,
          36,4,44,12,52,20,60,28,35,3,43,11,51,19,59,27,34,2,42,10,50,18,58,26,33,1,41,9,49,17,57,25);
my @E  = (32,1,2,3,4,5,4,5,6,7,8,9,8,9,10,11,12,13,12,13,14,15,16,17,16,17,18,19,20,21,20,21,22,23,24,25,
          24,25,26,27,28,29,28,29,30,31,32,1);
my @P  = (16,7,20,21,29,12,28,17,1,15,23,26,5,18,31,10,2,8,24,14,32,27,3,9,19,13,30,6,22,11,4,25);
my @PC1 = (57,49,41,33,25,17,9,1,58,50,42,34,26,18,10,2,59,51,43,35,27,19,11,3,60,52,44,36,
           63,55,47,39,31,23,15,7,62,54,46,38,30,22,14,6,61,53,45,37,29,21,13,5,28,20,12,4);
my @PC2 = (14,17,11,24,1,5,3,28,15,6,21,10,23,19,12,4,26,8,16,7,27,20,13,2,
           41,52,31,37,47,55,30,40,51,45,33,48,44,49,39,56,34,53,46,42,50,36,29,32);
my @SHIFT = (1,1,2,2,2,2,2,2,1,2,2,2,2,2,2,1);
my @S = (
 [14,4,13,1,2,15,11,8,3,10,6,12,5,9,0,7, 0,15,7,4,14,2,13,1,10,6,12,11,9,5,3,8, 4,1,14,8,13,6,2,11,15,12,9,7,3,10,5,0, 15,12,8,2,4,9,1,7,5,11,3,14,10,0,6,13],
 [15,1,8,14,6,11,3,4,9,7,2,13,12,0,5,10, 3,13,4,7,15,2,8,14,12,0,1,10,6,9,11,5, 0,14,7,11,10,4,13,1,5,8,12,6,9,3,2,15, 13,8,10,1,3,15,4,2,11,6,7,12,0,5,14,9],
 [10,0,9,14,6,3,15,5,1,13,12,7,11,4,2,8, 13,7,0,9,3,4,6,10,2,8,5,14,12,11,15,1, 13,6,4,9,8,15,3,0,11,1,2,12,5,10,14,7, 1,10,13,0,6,9,8,7,4,15,14,3,11,5,2,12],
 [7,13,14,3,0,6,9,10,1,2,8,5,11,12,4,15, 13,8,11,5,6,15,0,3,4,7,2,12,1,10,14,9, 10,6,9,0,12,11,7,13,15,1,3,14,5,2,8,4, 3,15,0,6,10,1,13,8,9,4,5,11,12,7,2,14],
 [2,12,4,1,7,10,11,6,8,5,3,15,13,0,14,9, 14,11,2,12,4,7,13,1,5,0,15,10,3,9,8,6, 4,2,1,11,10,13,7,8,15,9,12,5,6,3,0,14, 11,8,12,7,1,14,2,13,6,15,0,9,10,4,5,3],
 [12,1,10,15,9,2,6,8,0,13,3,4,14,7,5,11, 10,15,4,2,7,12,9,5,6,1,13,14,0,11,3,8, 9,14,15,5,2,8,12,3,7,0,4,10,1,13,11,6, 4,3,2,12,9,5,15,10,11,14,1,7,6,0,8,13],
 [4,11,2,14,15,0,8,13,3,12,9,7,5,10,6,1, 13,0,11,7,4,9,1,10,14,3,5,12,2,15,8,6, 1,4,11,13,12,3,7,14,10,15,6,8,0,5,9,2, 6,11,13,8,1,4,10,7,9,5,0,15,14,2,3,12],
 [13,2,8,4,6,15,11,1,10,9,3,14,5,0,12,7, 1,15,13,8,10,3,7,4,12,5,6,11,0,14,9,2, 7,11,4,1,9,12,14,2,0,6,10,13,15,3,5,8, 2,1,14,7,4,10,8,13,15,12,9,0,3,5,6,11]);
sub keys16 { my @k = map { 0 + $_ } split //, unpack "B64", shift; my @cd = map { $k[$_ - 1] } @PC1; my @c = @cd[0 .. 27]; my @dd = @cd[28 .. 55]; my @ks;
  for my $r (0 .. 15) { for (1 .. $SHIFT[$r]) { push @c, shift @c; push @dd, shift @dd } my @x = (@c, @dd); push @ks, [map { $x[$_ - 1] } @PC2] } @ks }
sub encrypt { my ($ks, $blk) = @_; my @b = map { 0 + $_ } split //, unpack "B64", $blk; @b = map { $b[$_ - 1] } @IP; my @l = @b[0 .. 31]; my @r = @b[32 .. 63];
  for my $k (@$ks) { my @e = map { $r[$_ - 1] } @E; my @o;
    for my $i (0 .. 7) { my @six = map { $e[6 * $i + $_] ^ $k->[6 * $i + $_] } 0 .. 5; my $row = 2 * $six[0] + $six[5]; my $col = 8 * $six[1] + 4 * $six[2] + 2 * $six[3] + $six[4];
      my $v = $S[$i][16 * $row + $col]; push @o, ($v >> 3) & 1, ($v >> 2) & 1, ($v >> 1) & 1, $v & 1 }
    my @fo = map { $o[$_ - 1] } @P; my @n = map { $l[$_] ^ $fo[$_] } 0 .. 31; @l = @r; @r = @n }
  my @pre = (@r, @l); pack "B64", join "", map { $pre[$_ - 1] } @FP }

my $ks = [keys16(pack "H*", "0123456789abcdef")];
# (the standard's own example: this key, "Now is t" gives 3fa40e8a984d4815)
die "xpfipsmac: the DES of this program is wrong\n" unless unpack("H*", encrypt($ks, "Now is t")) eq "3fa40e8a984d4815";

substr($d, $mo, 24) = "COOL MAC" . pack("V", $mo) . ("\0" x 8) . pack("V", $ck);
my $data = substr($d, 0, $ck) . substr($d, $ck + 4, $mo - $ck - 4) . substr($d, $mo + 24);
my $mac = "\0" x 8;
for (my $o = 0; $o + 8 <= length $data; $o += 8) { $mac = encrypt($ks, substr($data, $o, 8) ^ $mac) }
substr($d, $mo + 12, 8) = $mac;

substr($d, $ck, 4) = "\0\0\0\0";
my $sum = 0;
for (unpack "v*", (length($d) % 2 ? $d . "\0" : $d)) { $sum += $_; $sum = ($sum & 0xffff) + ($sum >> 16) }
$sum = ($sum & 0xffff) + ($sum >> 16);
substr($d, $ck, 4) = pack "V", ($sum + length $d) & 0xffffffff;

open my $w, ">:raw", "$img.tmp" or die "xpfipsmac: $img: $!\n"; print $w $d; close $w; rename "$img.tmp", $img or die "xpfipsmac: $img: $!\n";
printf "   xpfipsmac: %s: MAC %s at 0x%x\n", $img, unpack("H*", $mac), $mo;
