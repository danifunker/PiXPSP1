#!/usr/bin/perl
# xpcabdata.pl SRC.CAB OUT.CAB: a cabinet of the XP CD that holds data and some code (the x86 code the port
# never carries) written again with its data alone: IIS6.CAB, the 2,500 pages, scripts and help files of
# IIS, which also holds IIS_i386.cab and IIS_alpha.cab, the HTML Help control for the browser of a reader of
# the documentation. What is code is what tools/xpdatafile.pl calls code: an image, or a cabinet that holds
# one. The members keep their names and times; the new cabinet is one folder, stored (as the driver cabinet
# of tools/xpdrivercab.pl), which setup reads like any other. Needs 7z.
#   xpcabdata.pl SRC.CAB OUT.CAB      prints what it left out
use strict; use warnings;
use File::Temp qw(tempdir);
use File::Basename qw(dirname);
use File::Spec;
require(File::Spec->rel2abs(dirname(__FILE__)) . "/xpdatafile.pl");
our $CODE = $XPDataFile::CODE; $CODE = $XPDataFile::CODE;
my ($src, $out) = @ARGV; die "usage: xpcabdata.pl SRC.CAB OUT.CAB\n" unless defined $out;
open(my $h, "<:raw", $src) or die "xpcabdata: $src: $!\n"; my $d = do { local $/; <$h> }; close $h;
my @names = XPDataFile::cab_names($d); die "xpcabdata: $src is no cabinet\n" unless @names;
my %n; $n{lc $_}++ for @names; my @dup = grep { $n{$_} > 1 } keys %n;
die "xpcabdata: $src has a name twice (@dup)\n" if @dup;
my $t = tempdir(CLEANUP => 1);
my $log = `7z x -y -o$t "$src" 2>&1`; die "xpcabdata: 7z could not extract $src\n$log" if $?;
my (@files, @left);
for my $name (@names) {
    (my $p = $name) =~ s{\\}{/}g; my $f = "$t/$p";
    -f $f or die "xpcabdata: $name of $src was not extracted\n";
    if ($name =~ $CODE || !XPDataFile::is_data($f)) { push @left, $name; next }
    push @files, [$name, $f];
}
die "xpcabdata: nothing of $src is data\n" unless @files;
sub csum { my ($d, $s) = @_; my $n = length($d) >> 2;
    $s ^= $_ for unpack("V$n", $d);
    my $r = substr($d, $n * 4); my $l = length $r;
    if ($l) { my $u = 0; my @b = unpack("C*", $r);
        $u |= $b[0] << 16 if $l == 3; $u |= $b[$l == 3 ? 1 : 0] << 8 if $l >= 2; $u |= $b[$l - 1]; $s ^= $u }
    return $s & 0xffffffff }
my ($data, $cffile, $off) = ("", "", 0);
for my $f (@files) {
    open(my $i, "<:raw", $f->[1]) or die "$f->[1]: $!\n"; my $b = do { local $/; <$i> }; close $i; $b = "" unless defined $b;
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
die "xpcabdata: $src has more data than one folder holds\n" if $nb > 65535 || @files > 65535;
my $coff = 36 + 8; my $doff = $coff + length $cffile; my $size = $doff + length $blocks;
open(my $o, ">:raw", $out) or die "xpcabdata: $out: $!\n";
print $o "MSCF", pack("VVVVVCCvvvvv", 0, $size, 0, $coff, 0, 3, 1, 1, scalar @files, 0, 0x1234, 0),
         pack("Vvv", $doff, $nb, 0), $cffile, $blocks;
close $o;
printf "   wrote %s (%d files of %d, %d bytes; left out: %s)\n", $out, scalar @files, scalar @names, $size, join(" ", @left) || "nothing";
