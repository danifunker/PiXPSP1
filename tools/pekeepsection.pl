#!/usr/bin/perl
# pekeepsection.pl IMAGE SECTION...: what "link -edit -section:NAME,!d" does to a linked image: the
# sections named lose IMAGE_SCN_MEM_DISCARDABLE, so that a driver keeps them after its DriverEntry
# (spcmdcon.sys reads its messages from .rsrc for as long as it runs: POST_BUILD_CMD of its sources).
# The checksum of the image is computed again, which the kernel verifies when it loads a driver.
use strict; use warnings;
my ($file, @names) = @ARGV;
die "usage: pekeepsection.pl IMAGE SECTION...\n" unless $file && @names;
open my $f, "+<:raw", $file or die "$file: $!\n";
local $/; my $d = <$f>;
my $pe = unpack "V", substr $d, 0x3c, 4;
die "$file: not a PE image\n" unless substr($d, $pe, 4) eq "PE\0\0";
my ($nsec, $optsize) = (unpack("v", substr $d, $pe + 6, 2), unpack("v", substr $d, $pe + 20, 2));
my $sec = $pe + 24 + $optsize;
my %want = map { $_ => 1 } @names;
for my $i (0 .. $nsec - 1) {
    my $o = $sec + 40 * $i;
    (my $name = substr $d, $o, 8) =~ s/\0+$//;
    next unless delete $want{$name};
    my $c = unpack "V", substr $d, $o + 36, 4;
    substr($d, $o + 36, 4) = pack "V", $c & ~0x02000000;
    printf "   %s: %s kept (characteristics %08x -> %08x)\n", $file, $name, $c, $c & ~0x02000000;
}
die "$file: no section " . join(", ", sort keys %want) . "\n" if %want;
# the checksum: the 16-bit one's complement sum of the file with the field as zero, plus the length
my $cs = $pe + 24 + 64;
substr($d, $cs, 4) = "\0\0\0\0";
my $sum = 0;
my $pad = length($d) & 1 ? $d . "\0" : $d;
for my $w (unpack "v*", $pad) { $sum += $w; $sum = ($sum & 0xffff) + ($sum >> 16); }
$sum = ($sum & 0xffff) + ($sum >> 16);
substr($d, $cs, 4) = pack "V", $sum + length $d;
seek $f, 0, 0; print $f $d; close $f or die "$file: $!\n";
