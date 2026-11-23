#!/usr/bin/perl
# xpforward.pl: an export of a DLL made a forwarder to another DLL's (the loader then binds whoever
# imports it to the target): the string "DLL.NAME" written in the slack of the section that holds the export
# directory, after the directory's own data, the export's address made that of the string, and the
# directory's size (and the section's virtual size, within its raw data) made to reach over it, as the
# loader takes an export whose address lies inside the export directory for a forwarder.
#
# For the stand-in msvcrt.dll (PiNT's NT 4.0 ARM build): its __C_specific_handler does not read the scope
# tables of the compiler of the port, and every image that links msvcrt.lib took it from there (the DLL
# entry of msvcrt.lib, crtdll.obj, names it): an exception unwound through a __try of such an image hung
# or killed its thread. Forwarded to ntdll's (rtl, chandler.c of the tree), as Windows on ARM has it.
#
# Usage:  perl tools/xpforward.pl IN.dll OUT.dll NAME=DLL.TARGET...
#   e.g.  perl tools/xpforward.pl msvcrt.dll msvcrt.dll __C_specific_handler=NTDLL.__C_specific_handler
# Refused: an export not found, a section without the room, another export whose address would fall
# inside the directory once it reaches over the strings (it would be taken for a forwarder too).
use strict; use warnings;
@ARGV >= 3 or die "usage: xpforward.pl IN.dll OUT.dll NAME=DLL.TARGET...\n";
my ($in, $out, @fw) = @ARGV;
open my $h, "<:raw", $in or die "xpforward: $in: $!\n"; local $/; my $d = <$h>; close $h;
my $pe = unpack "V", substr $d, 0x3c, 4;
substr($d, $pe, 4) eq "PE\0\0" or die "xpforward: $in: not a PE image\n";
my $nsec = unpack "v", substr $d, $pe + 6, 2; my $opt = $pe + 24; my $optsz = unpack "v", substr $d, $pe + 20, 2;
unpack("v", substr $d, $opt, 2) == 0x10b or die "xpforward: $in: not a 32-bit image\n";
my $ddir = $opt + 96;                                   # the data directories of the 32-bit optional header
my ($erva, $esize) = unpack "VV", substr $d, $ddir, 8;
$erva or die "xpforward: $in: no exports\n";
my @sec;
for my $i (0 .. $nsec - 1) {
    my $o = $opt + $optsz + 40 * $i;
    my ($vs, $va, $rs, $rp) = unpack "VVVV", substr $d, $o + 8, 16;
    push @sec, { off => $o, vs => $vs, va => $va, rs => $rs, rp => $rp };
}
sub sec_of { my $r = shift; for (@sec) { return $_ if $r >= $_->{va} && $r < $_->{va} + ($_->{rs} > $_->{vs} ? $_->{rs} : $_->{vs}) } die sprintf("xpforward: rva %x in no section\n", $r) }
sub off { my $r = shift; my $s = sec_of($r); return $r - $s->{va} + $s->{rp} }
my ($nfunc, $nname, $afunc, $aname, $aord) = unpack "VVVVV", substr $d, off($erva) + 20, 20;
my %ix;
for my $i (0 .. $nname - 1) {
    my $nr = unpack "V", substr $d, off($aname) + 4 * $i, 4;
    my $o = off($nr); my $e = index $d, "\0", $o; my $n = substr $d, $o, $e - $o;
    $ix{$n} = unpack "v", substr $d, off($aord) + 2 * $i, 2;
}
my $s = sec_of($erva);
my $end = $erva + $esize;                               # where the strings go: after the directory
$end <= $s->{va} + $s->{vs} or die "xpforward: $in: the export directory reaches past its section\n";
for my $f (@fw) {
    my ($name, $target) = $f =~ /^([^=]+)=(\w+\.\w+)$/ or die "xpforward: $f: not NAME=DLL.TARGET\n";
    defined $ix{$name} or die "xpforward: $in: no export $name\n";
    my $str = "$target\0";
    my $room = $s->{va} + $s->{rs};                     # the raw data of the section, mapped as well
    my $o = off($end);
    $end + length($str) <= $room or die "xpforward: $in: no room in the section for $target\n";
    # (where other data follows the directory, msvcrt.dll's import directory: the string goes after the
    # virtual data of the section, and the directory reaches over that data, which the loader does not
    # read as exports: only an export address inside it would be taken for a forwarder, checked below)
    if (substr($d, $o, length $str) !~ /^\0*$/) {
        $end = $s->{va} + $s->{vs}; $o = off($end);
        $end + length($str) <= $room && substr($d, $o, length $str) =~ /^\0*$/ or die "xpforward: $in: no free room in the section for $target\n";
    }
    substr($d, $o, length $str) = $str;
    substr($d, off($afunc) + 4 * $ix{$name}, 4) = pack "V", $end;
    printf "xpforward: %s: %s -> %s (rva %x)\n", $in, $name, $target, $end;
    $end += length $str;
}
my $nsize = $end - $erva;
# (no other export may lie inside the directory as it now is)
my %fwd = map { (/^([^=]+)=/)[0] => 1 } @fw;
my %byord = reverse %ix;
for my $i (0 .. $nfunc - 1) {
    my $r = unpack "V", substr $d, off($afunc) + 4 * $i, 4;
    next if !$r || ($byord{$i} && $fwd{$byord{$i}});
    next if $r >= $erva && $r < $erva + $esize;         # a forwarder of the image already
    die sprintf("xpforward: %s: export %s at %x would fall inside the directory\n", $in, $byord{$i} // "#$i", $r) if $r >= $erva && $r < $erva + $nsize;
}
substr($d, $ddir + 4, 4) = pack "V", $nsize;
my $nvs = $end - $s->{va};
substr($d, $s->{off} + 8, 4) = pack "V", $nvs if $nvs > $s->{vs};
# (and the checksum of the optional header computed again, as the linker writes it: text setup takes a system image
# whose checksum does not match for one not copied correctly, "not a valid Windows XP system image": msvcrt.dll)
my $ck = $opt + 64;
substr($d, $ck, 4) = "\0\0\0\0";
my $sum = 0;
my @w = unpack "v*", (length($d) % 2 ? $d . "\0" : $d);
for (@w) { $sum += $_; $sum = ($sum & 0xffff) + ($sum >> 16); }
$sum = ($sum & 0xffff) + ($sum >> 16);
substr($d, $ck, 4) = pack "V", ($sum + length $d) & 0xffffffff;
open my $w, ">:raw", "$out.tmp" or die "xpforward: $out: $!\n"; print $w $d; close $w; rename "$out.tmp", $out or die "xpforward: $out: $!\n";
