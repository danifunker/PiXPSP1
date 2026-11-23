#!/usr/bin/perl
# xpguidlib.pl LIB [NAME-REGEX] > guids.c: the GUIDs of a library the XP tree has only as an x86
# binary (public\sdk\lib\i386\svcguid.lib, oledb.lib, wiaguid.lib: interface and class identifiers,
# the same on every processor), as a C source for the ARM library of the same name
# (build/make-xpguidlibs.sh). A GUID is an external symbol of a read-only data section without
# relocations, 16 bytes before the next symbol or the end of the section; NAME-REGEX keeps the
# symbols of a library that holds code too (d3dx.lib: CLSID_DirectDraw7).
use strict;
my ($lib, $re) = @ARGV; $re = qr/$re/ if defined $re;
open(my $f, '<:raw', $lib) or die "$lib: $!\n"; my $a = do { local $/; <$f> };
my (%guid, %dbid, $long);
# (or a single object: hlinkuuid.obj)
if (substr($a, 0, 8) ne "!<arch>\n") { obj($a); $a = "" }
for (my $p = 8; $p + 60 <= length $a;) {
    my $name = substr($a, $p, 16); my $size = substr($a, $p + 48, 10) + 0;
    my $m = substr($a, $p + 60, $size); $p += 60 + $size + ($size & 1);
    next if $name =~ m{^/ } || $name =~ m{^// };
    obj($m);
}
sub obj {
    my $m = shift; return if length $m < 20;
    my ($mach, $nsec, undef, $symp, $nsym, $opt) = unpack('vvVVVv', $m);
    return unless $mach == 0x14c && $symp && $symp + 18 * $nsym <= length $m;
    my @sec = map { [ unpack('a8VVVVVVvvV', substr($m, 20 + $opt + 40 * $_, 40)) ] } 0 .. $nsec - 1;
    my $strs = $symp + 18 * $nsym; my (@sym, %at);
    for (my $i = 0; $i < $nsym; $i++) {
        my ($n, $val, $s, $type, $scl, $aux) = unpack('a8VvvCC', substr($m, $symp + 18 * $i, 18));
        if (substr($n, 0, 4) eq "\0\0\0\0") { my $o = unpack('V', substr($n, 4)); $n = unpack('Z*', substr($m, $strs + $o, 512)) } else { $n = unpack('Z8', $n) }
        $i += $aux;
        next unless $s >= 1 && $s <= $nsec;
        push @{$at{$s}}, $val;
        push @sym, [ $n, $val, $s ] if $scl == 2;
    }
    for my $y (@sym) {
        my ($n, $val, $s) = @$y; my $c = $sec[$s - 1];
        my ($rawsize, $raw, $nrel, $flags) = @$c[3, 4, 7, 9];
        next if $nrel || !$raw || ($flags & 0x20) || !($flags & 0x40) || ($flags & 0x80000000);
        my $end = $rawsize; for (@{$at{$s}}) { $end = $_ if $_ > $val && $_ < $end }
        (my $c_name = $n) =~ s/^_//; next unless $c_name =~ /^[A-Za-z_]\w*$/;
        # (and the OLE DB column identifiers, DBID: a GUID, its kind and a property id, 24 bytes with no
        # pointer in them, DB_NULLID and DBCOLUMN_* of oledbdat.obj in mdacuuid.lib, which iasrecst.dll links through uuid.lib)
        if ($end - $val == 24 && $c_name =~ /^DB/) { $dbid{$c_name} //= substr($m, $raw + $val, 24); next }
        next unless $end - $val == 16;
        next if defined $re && $c_name !~ $re;
        $guid{$c_name} //= substr($m, $raw + $val, 16);
    }
}
print "/* the GUIDs of " . ($lib =~ s{.*/}{}r) . " (tools/xpguidlib.pl) */\n";
print "typedef struct { unsigned long a; unsigned short b, c; unsigned char d[8]; } XPGUID;\n";
for my $n (sort keys %guid) {
    my ($x, $b, $c, @d) = unpack('VvvC8', $guid{$n});
    printf "__declspec(selectany) extern const XPGUID %s = { 0x%08x, 0x%04x, 0x%04x, { %s } };\n", $n, $x, $b, $c, join(', ', map { sprintf '0x%02x', $_ } @d);
}
print "typedef struct { unsigned char b[24]; } XPDBID;\n" if %dbid;
for my $n (sort keys %dbid) {
    printf "__declspec(selectany) extern const XPDBID %s = { { %s } };\n", $n, join(', ', map { sprintf '0x%02x', $_ } unpack('C24', $dbid{$n}));
}
