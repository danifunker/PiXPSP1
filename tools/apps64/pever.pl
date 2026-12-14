#!/usr/bin/perl
# pever.pl [-check] [-arm64] IMAGE...: give an ARM64 image of the kit the versions of XP, operating system and subsystem
# 5.01, and its checksum again. The linker for ARM64 writes subsystem version 6.02 whatever -subsystem says
# (LNK4010), and XP's CreateProcess runs no image of a later version than its own (as tools/pe2img does it for
# the system's images, build/msvc.sh ntver). -check only says what an image is: machine, PE32+, the versions,
# the subsystem; it ends with 1 when one is not an ARM64 image of 5.01. -arm64 passes over an image that is not
# ARM64 (a host tool a build made) instead of stopping.
use strict; use warnings;
my ($check, $only) = (0, 0);
while (@ARGV && $ARGV[0] =~ /^-/) { my $o = shift; $check = 1 if $o eq "-check"; $only = 1 if $o eq "-arm64"; }
my $bad = 0;
for my $f (@ARGV) {
    open(my $h, '+<:raw', $f) or die "pever: $f: $!\n";
    local $/; my $d = <$h>;
    my $pe = unpack('V', substr($d, 0x3c, 4));
    substr($d, $pe, 4) eq "PE\0\0" or die "pever: $f is not a PE image\n";
    my $mach = unpack('v', substr($d, $pe + 4, 2));
    my $oh = $pe + 24;
    my $magic = unpack('v', substr($d, $oh, 2));
    my ($osj, $osn, $imj, $imn, $ssj, $ssn) = unpack('v6', substr($d, $oh + 40, 12));
    my $sub = unpack('v', substr($d, $oh + 68, 2));
    my %sn = (1 => 'native', 2 => 'windows', 3 => 'console');
    if ($check) {
        my $ok = $mach == 0xAA64 && $magic == 0x20b && "$osj.$osn" eq '5.1' && "$ssj.$ssn" eq '5.1';
        printf "%s %s: machine %04X, %s, os %d.%02d, subsystem %s %d.%02d\n", $ok ? 'ok ' : 'BAD', $f, $mach,
            $magic == 0x20b ? 'PE32+' : 'PE32', $osj, $osn, $sn{$sub} // $sub, $ssj, $ssn;
        $bad = 1 unless $ok; close $h; next;
    }
    if ($only && !($mach == 0xAA64 && $magic == 0x20b)) { close $h; next; }
    $mach == 0xAA64 && $magic == 0x20b or die "pever: $f is not an ARM64 PE32+ image\n";
    substr($d, $oh + 40, 4) = pack('v2', 5, 1);   # operating system
    substr($d, $oh + 48, 4) = pack('v2', 5, 1);   # subsystem
    # (the checksum of the image, as imagehlp's CheckSumMappedFile makes it: the 16-bit sum of the file with the
    # checksum field counted as 0, plus the length of the file)
    substr($d, $oh + 64, 4) = pack('V', 0);
    my $s = 0; my $n = length($d); my $p = $d . ($n % 2 ? "\0" : '');
    $s += $_ for unpack('v*', $p);
    $s = ($s & 0xffff) + ($s >> 16) while $s > 0xffff;
    substr($d, $oh + 64, 4) = pack('V', $s + $n);
    seek($h, 0, 0); print $h $d; close $h;
}
exit $bad;
