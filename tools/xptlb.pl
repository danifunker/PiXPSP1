#!/usr/bin/perl
# A type library out of an image of the XP SP1 CD: the TYPELIB resource of a DLL or program, which
# its resource script embeds from a .tlb the build of the tree makes with MIDL (shldisp.tlb in
# shell32.dll). The MIDL of the port, run on the host, cannot write type libraries, so the build
# takes them from the CD: a type library is the description of interfaces (names, identifiers,
# the types of arguments), data that is the same for every processor, not code.
#
#   xptlb.pl IMAGE                 the TYPELIB resources of IMAGE: "id<TAB>size" lines
#   xptlb.pl IMAGE ID OUT.tlb      resource ID (a number, or a name; "-" for the only one) to a file
use strict; use warnings;
my ($img, $id, $out) = @ARGV; die "usage: xptlb.pl IMAGE [ID OUT.tlb]\n" unless defined $img;
open(my $f, "<:raw", $img) or die "xptlb: $img: $!\n"; local $/; my $d = <$f>; close $f;
die "xptlb: $img is no image\n" unless substr($d, 0, 2) eq "MZ";
my $pe = unpack("V", substr($d, 0x3c, 4)); die "xptlb: $img is no PE image\n" unless substr($d, $pe, 4) eq "PE\0\0";
my ($nsec, $optsz) = (unpack("v", substr($d, $pe + 6, 2)), unpack("v", substr($d, $pe + 20, 2)));
my $opt = $pe + 24; my $magic = unpack("v", substr($d, $opt, 2));
my $dirs = $opt + ($magic == 0x20b ? 112 : 96);                 # the data directories: PE32+ or PE32
my ($rrva, $rsize) = unpack("VV", substr($d, $dirs + 2 * 8, 8)); # the resource directory is the third
die "xptlb: $img has no resources\n" unless $rrva;
my @sec; for my $i (0 .. $nsec - 1) { my $s = $opt + $optsz + 40 * $i; my ($vsz, $va, $rsz, $raw) = unpack("VVVV", substr($d, $s + 8, 16)); push @sec, [$va, $vsz > $rsz ? $vsz : $rsz, $raw] }
sub off { my $rva = shift; for (@sec) { return $rva - $_->[0] + $_->[2] if $rva >= $_->[0] && $rva < $_->[0] + $_->[1] } die "xptlb: no section for address $rva\n" }
my $base = off($rrva);
# the entries of a resource directory: [name or number, offset, is a directory]
sub entries {
    my $o = $base + shift; my ($nn, $ni) = unpack("vv", substr($d, $o + 12, 4)); my @e;
    for my $i (0 .. $nn + $ni - 1) {
        my ($name, $to) = unpack("VV", substr($d, $o + 16 + 8 * $i, 8));
        if ($name & 0x80000000) { my $s = $base + ($name & 0x7fffffff); my $l = unpack("v", substr($d, $s, 2)); $name = join("", map { chr } unpack("v$l", substr($d, $s + 2, 2 * $l))) }
        push @e, [$name, $to & 0x7fffffff, ($to & 0x80000000) ? 1 : 0];
    }
    return @e;
}
my $want = uc($ENV{XPRES_TYPE} || "TYPELIB");   # (or another kind of data: MOFDATA, the binary MOF of an image; SIAMDB, the Thai dictionaries of gdiplus.dll)
my ($type) = grep { uc $_->[0] eq $want && $_->[2] } entries(0);
my @libs = $type ? entries($type->[1]) : ();
if (!defined $id) { for my $l (@libs) { my ($lang) = entries($l->[1]); my ($rva, $size) = unpack("VV", substr($d, $base + $lang->[1], 8)); print "$l->[0]\t$size\n" } exit(@libs ? 0 : 1) }
die "usage: xptlb.pl IMAGE ID OUT.tlb\n" unless defined $out;
die "xptlb: $img has no type library\n" unless @libs;
my ($lib) = $id eq "-" ? (@libs == 1 ? @libs : ()) : grep { lc $_->[0] eq lc $id } @libs;
die "xptlb: $img has no type library $id (it has: " . join(" ", map { $_->[0] } @libs) . ")\n" unless $lib;
my ($lang) = entries($lib->[1]); my ($rva, $size) = unpack("VV", substr($d, $base + $lang->[1], 8));
my $t = substr($d, off($rva), $size);
die "xptlb: resource $lib->[0] of $img is no type library\n" unless $want ne "TYPELIB" || $t =~ /^(MSFT|SLTG)/;
open(my $o, ">:raw", $out) or die "xptlb: $out: $!\n"; print $o $t; close $o;
