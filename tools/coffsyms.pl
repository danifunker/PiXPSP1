#!/usr/bin/perl
# coffsyms.pl FILE: the symbol table of a Microsoft COFF image or object (a reference binary,
# such as Windows 2000 RC2's Alpha osloader.exe, which kept its): each symbol as
# "VALUE SECTION CLASS NAME", the value an address (image base added for an image) or an
# offset. Works for any machine (COFF, PE: the symbol table the file header points to).
use strict; use warnings;
my $f = shift or die "usage: coffsyms.pl FILE\n";
open(my $h, '<:raw', $f) or die "$f: $!\n";
local $/; my $d = <$h>;
my $o = 0; my $base = 0;
# a PE image: the COFF header after its signature, the image base of its optional header
if (substr($d, 0, 2) eq 'MZ') {
    $o = unpack('V', substr($d, 0x3c, 4));
    die "$f: not PE\n" unless substr($d, $o, 4) eq "PE\0\0";
    $o += 4;
}
my ($machine, $nsect, $time, $symptr, $nsym, $optsz) = unpack('vvVVVv', substr($d, $o, 18));
die "$f: no symbol table\n" unless $symptr && $nsym;
if ($optsz) {
    my $magic = unpack('v', substr($d, $o + 20, 2));
    $base = unpack('V', substr($d, $o + 20 + 28, 4)) if $magic == 0x10b && $optsz >= 32;
}
# the section headers: their names and virtual addresses
my @sect;
for my $i (0 .. $nsect - 1) {
    my ($name, $vsize, $va) = unpack('a8VV', substr($d, $o + 20 + $optsz + 40 * $i, 16));
    $name =~ s/\0.*//s;
    push @sect, [$name, $va];
}
my $strtab = $symptr + 18 * $nsym;
for (my $i = 0; $i < $nsym; $i++) {
    my $r = substr($d, $symptr + 18 * $i, 18);
    my ($n, $value, $sec, $type, $class, $aux) = unpack('a8Vs<vCC', $r);
    my $name;
    if (substr($n, 0, 4) eq "\0\0\0\0") {
        my $off = unpack('V', substr($n, 4, 4));
        $name = unpack('Z*', substr($d, $strtab + $off, 256));
    } else {
        ($name = $n) =~ s/\0.*//s;
    }
    my $sname = $sec > 0 && $sec <= @sect ? $sect[$sec - 1][0] : $sec == 0 ? 'UNDEF' : $sec == -1 ? 'ABS' : 'DEBUG';
    my $v = $value;
    $v += $base + $sect[$sec - 1][1] if $sec > 0 && $sec <= @sect && $base;
    printf "%08x %-8s %3d %s\n", $v, $sname, $class, $name;
    $i += $aux;
}
