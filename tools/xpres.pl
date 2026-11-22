#!/usr/bin/perl
# The resources of an image of the XP SP1 CD as a resource file (.res, as rc writes it), for a
# resource-only DLL the tree has no source of (xpsp1res.dll: the strings, dialogs, bitmaps, icons
# and pages Service Pack 1 added, kept out of the localized DLLs it changed). Resources are data,
# the same for every processor: each keeps its type, name, language and bytes, and the linker
# makes of the file the same resource section.
#
#   xpres.pl IMAGE OUT.res...      the resources of IMAGE, written to each OUT.res
use strict; use warnings; use File::Path qw(make_path); use File::Basename qw(dirname);
my ($img, @out) = @ARGV; die "usage: xpres.pl IMAGE OUT.res...\n" unless @out;
open(my $f, "<:raw", $img) or die "xpres: $img: $!\n"; local $/; my $d = <$f>; close $f;
die "xpres: $img is no image\n" unless substr($d, 0, 2) eq "MZ";
my $pe = unpack("V", substr($d, 0x3c, 4)); die "xpres: $img is no PE image\n" unless substr($d, $pe, 4) eq "PE\0\0";
my ($nsec, $optsz) = (unpack("v", substr($d, $pe + 6, 2)), unpack("v", substr($d, $pe + 20, 2)));
my $opt = $pe + 24; my $magic = unpack("v", substr($d, $opt, 2));
my $dirs = $opt + ($magic == 0x20b ? 112 : 96);
my ($rrva) = unpack("V", substr($d, $dirs + 2 * 8, 4)); die "xpres: $img has no resources\n" unless $rrva;
my @sec; for my $i (0 .. $nsec - 1) { my $s = $opt + $optsz + 40 * $i; my ($vsz, $va, $rsz, $raw) = unpack("VVVV", substr($d, $s + 8, 16)); push @sec, [$va, $vsz > $rsz ? $vsz : $rsz, $raw] }
sub off { my $rva = shift; for (@sec) { return $rva - $_->[0] + $_->[2] if $rva >= $_->[0] && $rva < $_->[0] + $_->[1] } die "xpres: no section for address $rva\n" }
my $base = off($rrva);
# the entries of a directory: [name (a number, or a string), offset, is a directory]
sub entries {
    my $o = $base + shift; my ($nn, $ni) = unpack("vv", substr($d, $o + 12, 4)); my @e;
    for my $i (0 .. $nn + $ni - 1) {
        my ($name, $to) = unpack("VV", substr($d, $o + 16 + 8 * $i, 8));
        if ($name & 0x80000000) { my $s = $base + ($name & 0x7fffffff); my $l = unpack("v", substr($d, $s, 2)); $name = [unpack("v$l", substr($d, $s + 2, 2 * $l))] }
        push @e, [$name, $to & 0x7fffffff, ($to & 0x80000000) ? 1 : 0];
    }
    @e;
}
# a type or name in a resource file: 0xFFFF and the number, or the string in UTF-16 with its null
sub id { my $n = shift; ref $n ? pack("v*", @$n, 0) : pack("vv", 0xffff, $n) }
sub pad4 { my $s = shift; $s . ("\0" x ((4 - length($s) % 4) % 4)) }
# the file begins with an empty entry (32 bytes); each entry: its header (sizes, type, name, then data
# version, memory flags, language, version, characteristics), the data, each padded to 4 bytes
my $res = pack("VV", 0, 32) . id(0) . id(0) . pack("VvvVV", 0, 0, 0, 0, 0);
my $n = 0;
for my $t (entries(0)) {
    next unless $t->[2];
    for my $r (entries($t->[1])) {
        next unless $r->[2];
        for my $l (entries($r->[1])) {
            next if $l->[2];
            my ($drva, $dsz) = unpack("VV", substr($d, $base + $l->[1], 8));
            my $h = pad4(id($t->[0]) . id($r->[0])) . pack("VvvVV", 0, 0x1030, $l->[0], 0, 0);
            $res .= pad4(pack("VV", $dsz, 8 + length $h) . $h . substr($d, off($drva), $dsz));
            $n++;
        }
    }
}
for my $o (@out) { make_path(dirname($o)); open(my $w, ">:raw", $o) or die "xpres: $o: $!\n"; print $w $res; close $w }
print "xpres: $n resources of $img in @out\n";
