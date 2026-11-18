#!/usr/bin/perl
# The driver cabinet of the setup source and its index: text setup opens drvindex.inf and each cabinet
# its [Cabs] names before it copies a file, and takes a driver out of the cabinet when a device needs
# it; the CD's cabinets (driver.cab, sp1.cab) are x86 code. This writes the port's own: driver.cab
# with the files of the CD's index (CDINDEX: its [driver] and [SP1] lists) that the port has built
# (IMAGEDIR, but those with unresolved names), stored (no compression: a cabinet of one folder), and
# drvindex.inf naming it.
#   xpdrivercab.pl CDINDEX IMAGEDIR OUTDIR      -> OUTDIR/driver.cab, OUTDIR/drvindex.inf
use strict; use warnings;
my ($cdindex, $imgdir, $out) = @ARGV;
die "usage: xpdrivercab.pl CDINDEX IMAGEDIR OUTDIR\n" unless defined $out;
my (%want, $sec);
open(my $c, "<", $cdindex) or die "$cdindex: $!\n";
while (<$c>) { s/[\r\n]+$//; s/^\s+|\s+$//g; next if $_ eq "" || /^;/;
    if (/^\[(.+)\]$/) { $sec = lc $1; next }
    $want{lc $_} = 1 if defined $sec && $sec =~ /^(driver|sp1)$/ }
close $c;
opendir(my $d, $imgdir) or die "$imgdir: $!\n";
my %img = map { lc $_ => $_ } grep { -f "$imgdir/$_" } readdir $d; closedir $d;
my @files;
for my $n (sort keys %want) {
    my $f = $img{$n} or next;
    (my $u = $n) =~ s/\.[^.]*$/.unresolved/;
    next if $img{$u} && -s "$imgdir/$img{$u}";
    push @files, [$n, "$imgdir/$f"];
}
die "xpdrivercab: none of the files of the index is built\n" unless @files;
# the cabinet: CFHEADER, one CFFOLDER (stored), a CFFILE for each file, the CFDATA blocks of the folder
sub csum { my ($d, $s) = @_; my $n = length($d) >> 2;
    $s ^= $_ for unpack("V$n", $d);
    my $r = substr($d, $n * 4); my $l = length $r;
    if ($l) { my $u = 0; my @b = unpack("C*", $r);
        $u |= $b[0] << 16 if $l == 3; $u |= $b[$l == 3 ? 1 : 0] << 8 if $l >= 2; $u |= $b[$l - 1]; $s ^= $u }
    return $s & 0xffffffff }
my ($data, $cffile, $off) = ("", "", 0);
for my $f (@files) {
    open(my $h, "<:raw", $f->[1]) or die "$f->[1]: $!\n"; local $/; my $b = <$h>; close $h;
    my @t = localtime((stat $f->[1])[9]);
    my $date = (($t[5] - 80) << 9) | (($t[4] + 1) << 5) | $t[3];
    my $time = ($t[2] << 11) | ($t[1] << 5) | ($t[0] >> 1);
    $cffile .= pack("VVvvvv", length $b, $off, 0, $date, $time, 0x20) . $f->[0] . "\0";
    $data .= $b; $off += length $b;
}
my ($blocks, $nb) = ("", 0);
for (my $p = 0; $p < length $data; $p += 32768) {
    my $b = substr($data, $p, 32768); my $l = length $b;
    my $hd = pack("vv", $l, $l);
    $blocks .= pack("V", csum($hd, csum($b, 0))) . $hd . $b; $nb++;
}
my $hdr = 36; my $fold = 8;
my $coff = $hdr + $fold;                       # the first CFFILE
my $doff = $coff + length $cffile;             # the first CFDATA
my $size = $doff + length $blocks;
open(my $o, ">:raw", "$out/driver.cab") or die "$out/driver.cab: $!\n";
print $o "MSCF", pack("VVVVVCCvvvvv", 0, $size, 0, $coff, 0, 3, 1, 1, scalar @files, 0, 0x1234, 0),
         pack("Vvv", $doff, $nb, 0), $cffile, $blocks;
close $o;
open(my $i, ">:raw", "$out/drvindex.inf") or die "$out/drvindex.inf: $!\n";
print $i map { "$_\r\n" } "[Version]", "signature=\"\$Windows NT\$\"", "CabFiles=driver", "", "[driver]",
    (map { $_->[0] } @files), "", "[Cabs]", "driver=driver.cab";
close $i;
printf "   wrote driver.cab (%d files, %d bytes) and drvindex.inf\n", scalar @files, $size;
