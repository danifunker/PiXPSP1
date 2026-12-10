#!/usr/bin/perl
# xpcomplusdata.pl: the static data of the COM+ catalog of XP SP1 (no source tree has it) as C++, read
# from the x86 image of the CD. One kind of data per run:
#   xpcomplusdata.pl wiring CLBCATQ.DLL > stwiring.cpp
#       the wiring of the Simple Tables v1 dispenser (clbcatq.dll, stdispenser.cpp): the databases,
#       the tables of the server and of the client side, the classes of the table implementations and
#       their DLLs, the tables over which the dispenser puts the logic of the catalog server
# The image is the XP SP1 clbcatq.dll (5.1.2600.1106 era, image base 0x76fd0000); the addresses of the
# arrays are those of that image. Names: the tables of the COMReg schema are named by their number (the
# locator of the .clb table, an index into the schema's tables, whose names are in the image); the
# other identifiers by their first field, with what they are in a comment.
use strict;
my ($what, $dll) = @ARGV;
die "usage: xpcomplusdata.pl wiring CLBCATQ.DLL\n" unless $what && $dll;
open my $h, '<:raw', $dll or die "$dll: $!"; local $/; my $d = <$h>; close $h;
my $pe = unpack 'V', substr($d, 0x3c, 4); my $nsec = unpack 'v', substr($d, $pe + 6, 2);
my $opt = unpack 'v', substr($d, $pe + 20, 2); my $base = unpack 'V', substr($d, $pe + 52, 4);
die "not the XP SP1 clbcatq.dll (image base)\n" unless $base == 0x76fd0000;
my @sec; for my $i (0 .. $nsec - 1) { my $s = $pe + 24 + $opt + 40 * $i; my ($n, $vs, $va, $rs, $ro) = unpack 'Z8VVVV', substr($d, $s, 24); push @sec, [$n, $va + $base, $vs, $ro, $rs]; }
sub off { my $v = shift; for (@sec) { return $v - $_->[1] + $_->[3] if $v >= $_->[1] && $v < $_->[1] + $_->[4] } die sprintf("no %x\n", $v) }
sub dw { unpack 'V', substr($d, off($_[0]), 4) }
sub guid { my $o = off($_[0]); my ($a, $b, $c, $e) = unpack 'VvvA8', substr($d, $o, 16); [$a, $b, $c, unpack 'C8', $e] }
sub gstr { my $g = shift; sprintf "%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x", @$g }
sub ginit { my $g = shift; sprintf "{0x%08x, 0x%04x, 0x%04x, {0x%02x, 0x%02x, 0x%02x, 0x%02x, 0x%02x, 0x%02x, 0x%02x, 0x%02x}}", @$g }
sub wstr { my $o = off($_[0]); my $s = substr($d, $o, 1024); $s =~ /^((?:[^\0].|\0[^\0])*?)\0\0/s; my $w = $1 // ''; $w .= "\0" if length($w) & 1; $w =~ s/(.)\0/$1/gs; $w }
sub cstr { my $s = shift; $s =~ s/\\/\\\\/g; "L\"$s\"" }

die "unknown data: $what\n" unless $what eq 'wiring' || $what eq 'fixedmeta' || $what eq 'schemablobs';
if ($what eq 'schemablobs') { schemablobs(); exit 0 }
if ($what eq 'fixedmeta') { fixedmeta(); exit 0 }

# The tables of the COMReg 1.5 schema, in their order (the names of the schema blob)
my $names = substr($d, off(0x76fd79e0), 0xd9c); my @comreg = grep { /^COMReg\.[A-Za-z]+$/ } split /\0/, $names;
# The DLLs of the classes (7703c620: 0x22 of {pclsid, wszDll, hInst, pfnDllGetClassObject})
my %dllof; for my $i (0 .. 0x21) { my $a = 0x7703c620 + 16 * $i; $dllof{gstr(guid(dw($a)))} = wstr(dw($a + 4)) }

my (%gname, @gorder, %gcomment);
sub name { my ($ptr, $kind, $comment) = @_; return 'NULL' unless $ptr; my $g = guid($ptr); my $s = gstr($g);
  unless ($gname{$s}) { $gname{$s} = sprintf "%s_%08x", $kind, $g->[0]; push @gorder, [$s, $g]; }
  $gcomment{$s} //= $comment if $comment; "&$gname{$s}" }
sub loc { my $p = shift; $p ? cstr(wstr($p)) : 'NULL' }

my @out;
# the databases (76fe0608: 5 of {pdid, pclsidMeta, wszMetaLocator, fFlags, pclsidClient, pclsidServer,
# wszClientLocator, wszServerLocator, reserved})
push @out, "// The databases (76fe0608): the meta, the client and the server data table of each\n";
push @out, "const DatabaseWiring g_aDatabaseWiring[cDATABASEWIRING] =\n{\n";
for my $i (0 .. 4) { my $a = 0x76fe0608 + 36 * $i; my @f = map { dw($a + 4 * $_) } 0 .. 8;
  push @out, sprintf "\t{%s, %s, %s, 0x%08x, %s, %s, %s, %s, 0x%x},\n", name($f[0], 'did'), name($f[1], 'clsid'), loc($f[2]), $f[3],
    name($f[4], 'clsid'), name($f[5], 'clsid'), loc($f[6]), loc($f[7]), $f[8] }
push @out, "};\n\n";
# the tables of the server side (76fdece0: 0x4e of {ptid, pclsidDataTable, wszLocator, pclsidLogic, fFlags})
push @out, "// The tables of the server side (76fdece0): data table, its locator, the logic over it\n";
push @out, "const TableWiring g_aServerTableWiring[cSERVERTABLEWIRING] =\n{\n";
for my $i (0 .. 0x4d) { my $a = 0x76fdece0 + 20 * $i; my @f = map { dw($a + 4 * $_) } 0 .. 4;
  my $l = $f[2] ? wstr($f[2]) : undef; my $c = gstr(guid($f[1])) if $f[1];
  my $tname = (defined $l && $l =~ /^\d+$/ && $c eq '07d26616-6136-11d1-8c9c-00c04fc3261d' && $comreg[$l]) ? $comreg[$l] : undef;
  my $n = name($f[0], 'tid', $tname ? "the $tname table of the RegDB" : (defined $l && $l =~ /^\d+\\/ ? "the registry key $l" : undef));
  if ($tname) { (my $t = $tname) =~ s/^COMReg\./tidCOMReg_/; my $s = gstr(guid($f[0])); $gname{$s} = $t; $n = "&$t" }
  push @out, sprintf "\t{%s, %s, %s, %s, 0x%08x},\n", $n, name($f[1], 'clsid'), loc($f[2]), name($f[3], 'clsid'), $f[4] }
push @out, "};\n\n";
# the tables of the client side (76fe0bc0: 3 of {ptid, pclsidDataTable, wszLocator, pclsidLogic, fFlags, reserved})
push @out, "// The tables of the client side (76fe0bc0)\n";
push @out, "const ClientTableWiring g_aClientTableWiring[cCLIENTTABLEWIRING] =\n{\n";
for my $i (0 .. 2) { my $a = 0x76fe0bc0 + 24 * $i; my @f = map { dw($a + 4 * $_) } 0 .. 5;
  push @out, sprintf "\t{%s, %s, %s, %s, 0x%08x, 0x%x},\n", name($f[0], 'tid'), name($f[1], 'clsid'), loc($f[2]), name($f[3], 'clsid'), $f[4], $f[5] }
push @out, "};\n\n";
# the classes of the table implementations and their DLLs (7703c620, in .data: the DLL handle and its
# DllGetClassObject are kept there once loaded)
push @out, "// The classes of the table implementations and their DLLs (7703c620; the dispenser keeps the module\n// and its DllGetClassObject in an entry once it has loaded it)\n";
push @out, "ClassDll g_aClassDll[cCLASSDLL] =\n{\n";
for my $i (0 .. 0x21) { my $a = 0x7703c620 + 16 * $i; my @f = map { dw($a + 4 * $_) } 0 .. 3;
  push @out, sprintf "\t{%s, %s, NULL, NULL},\n", name($f[0], 'clsid', $dllof{gstr(guid($f[0]))}), loc($f[1]) }
push @out, "};\n\n";
# the tables the catalog server's logic goes over (7703c000: 10 tids)
push @out, "// The tables of the catalog that get the logic of the catalog server (75c9378a-...) over them\n// when they are written on the server side (7703c000)\n";
push @out, "const GUID* const g_apTidsWithServerLogic[cTIDSWITHSERVERLOGIC] =\n{\n";
for my $i (0 .. 9) { push @out, sprintf "\t%s,\n", name(dw(0x7703c000 + 4 * $i), 'tid') }
push @out, "};\n";

print <<'EOF';
//
// stwiring.cpp: the wiring of the Simple Tables v1 dispenser of COM+ (which store and which logic
// implement each database and table of the catalog), the static data of stdispenser.cpp of the COM+
// tree, which no tree has. Generated by tools/xpcomplusdata.pl (wiring) from the x86 clbcatq.dll of the
// XP SP1 CD (the arrays at 76fe0608, 76fdece0, 76fe0bc0, 7703c620, 7703c000 of the image): do not edit,
// run the tool again. The identifiers are named by their first field (did_, tid_, clsid_), the tables of
// the COMReg schema of the RegDB by their name in the schema (their locator is their number in it).
//

#include "stdispenser.h"

EOF
for my $e (@gorder) { my ($s, $g) = @$e;
  printf "const GUID %s = %s;%s\n", $gname{$s}, ginit($g), $gcomment{$s} ? "  // $gcomment{$s}" : "" }
print "\n", @out;

# ---------------------------------------------------------------------------------------------------
# fixedmeta: the fixed tables of sdtfxd.cpp (clbcatq.dll's CLSID 819469d2-...): per database (the maps
# at 76fdf608, of the column meta of the tables of three databases, and 76fdf630, of the tables of the
# meta database itself, which are the dispenser's wiring) the tables {tid, cColumns, column meta, cRows,
# rows}, each row cColumns cells of a pointer size: a DBTYPE_UI4 value, or a pointer to a string or a GUID.
# The rows of the meta database's tables are the arrays of stwiring.cpp, named here. Some of the table
# entries are in .data and get their rows from a variable in a dynamic initializer of the image (76fd377b);
# here they are initialized statically with the same rows.
sub fixedmeta {
  my %dyn = (0x7703ca78 => 0x7703c840, 0x7703ca8c => 0x7703c844, 0x7703caa0 => 0x7703c848, 0x7703cab4 => 0x7703c84c,
             0x7703cac8 => 0x7703c850, 0x7703cadc => 0x7703c854, 0x7703caf0 => 0x7703c858, 0x7703cb90 => 0x7703c85c);
  my %wiringarrays = (0x76fe0608 => 'g_aDatabaseWiring', 0x76fe0bc0 => 'g_aClientTableWiring', 0x76fdece0 => 'g_aServerTableWiring');
  my (%colmeta, %data, @dataorder, @colorder, %gn, @gorder, @out);
  my $gname = sub { my $p = shift; my $g = guid($p); my $s = gstr($g); unless ($gn{$s}) { $gn{$s} = sprintf "guid_%08x_%04x", $g->[0], $g->[1]; push @gorder, [$s, $g] } "&$gn{$s}" };
  my @maps = ([0x76fdf608, 3, 'g_aColumnMetaDatabases', 'the column meta of the tables of three databases (76fdf608)'],
              [0x76fdf630, 1, 'g_aTableDatabases', 'the tables of the meta database (76fdf630)']);
  for my $m (@maps) {
    my ($ma, $mn, $mname, $mcomment) = @$m; my @dbs;
    for my $i (0 .. $mn - 1) { my $e = $ma + 12 * $i; my ($pdid, $p, $n) = map { dw($e + 4 * $_) } 0 .. 2;
      my @tables;
      for my $t (0 .. $n - 1) { my $te = $p + 20 * $t; my @x = map { dw($te + 4 * $_) } 0 .. 4;
        $x[4] = dw($dyn{$te + 16}) if exists $dyn{$te + 16};
        my ($ptid, $ccol, $pcm, $crow, $pdata) = @x;
        unless (exists $colmeta{$pcm}) { $colmeta{$pcm} = [map { [map { dw($pcm + 16 * $_ + 4 * $_[0]) } 0] } 0]; push @colorder, [$pcm, $ccol] }
        my $dn = 'NULL';
        if ($pdata) {
          if ($wiringarrays{$pdata}) { $dn = "(const void* const*) $wiringarrays{$pdata}" }
          else { $dn = sprintf "g_rows_%08x", $pdata; unless ($data{$pdata}) { $data{$pdata} = [$pcm, $ccol, $crow]; push @dataorder, $pdata } elsif ($data{$pdata}[2] < $crow) { $data{$pdata}[2] = $crow } }
        }
        push @tables, sprintf "\t{%s, %d, g_acolmetai_%08x, %d, %s},\n", $gname->($ptid), $ccol, $pcm, $crow, $dn;
      }
      my $tn = sprintf "g_aTables_%08x", $p;
      push @out, "static const TidToWire ${tn}[] =\n{\n", @tables, "};\n";
      push @dbs, sprintf "\t{%s, %s, %d},\n", $gname->($pdid), $tn, $n;
    }
    push @out, "\n// $mcomment\nconst DatabaseTables ${mname}[] =\n{\n", @dbs, "};\nconst ULONG " . cname($mname) . " = $mn;\n\n";
  }
  # the column meta of the tables (16 bytes a column: index, dbType, cbSize, fMeta)
  my @cm; for my $c (@colorder) { my ($pcm, $ccol) = @$c;
    push @cm, sprintf "static const ColumnMetaI g_acolmetai_%08x[] =\n{\n", $pcm;
    for my $i (0 .. $ccol - 1) { my @f = map { dw($pcm + 16 * $i + 4 * $_) } 0 .. 3; push @cm, sprintf "\t{%d, 0x%x, 0x%x, 0x%x},\n", $f[0], $f[1], $f[2] == 0xffffffff ? ~0 & 0xffffffff : $f[2], $f[3] }
    push @cm, "};\n" }
  # the rows
  my @rows; for my $pdata (@dataorder) { my ($pcm, $ccol, $crow) = @{$data{$pdata}};
    my @types = map { dw($pcm + 16 * $_ + 4) } 0 .. $ccol - 1;
    push @rows, sprintf "static const void* const g_rows_%08x[] =\n{\n", $pdata;
    for my $r (0 .. $crow - 1) { my @cells;
      for my $c (0 .. $ccol - 1) { my $v = dw($pdata + 4 * ($r * $ccol + $c)); my $t = $types[$c];
        if ($t == 0x13) { push @cells, sprintf "(const void*)(ULONG_PTR) 0x%x", $v }
        elsif (!$v) { push @cells, 'NULL' }
        elsif ($t == 0x82) { push @cells, cstr(wstr($v)) }
        elsif ($t == 0x48) { push @cells, $gname->($v) }
        else { die sprintf "type %x of a cell at %x\n", $t, $pdata } }
      push @rows, "\t" . join(', ', @cells) . ",\n" }
    push @rows, "};\n" }
  print <<'EOT';
//
// sdtfxd_data.cpp: the fixed tables of the Simple Tables v1 of COM+ (the data of comcat\sdtfxdr\sdtfxd.cpp
// of the COM+ tree, which no tree has): the column meta of the tables of the catalog's databases (for each
// column: index, type, size, meta flags, and for the registry database the registry type, size, key
// and value it is stored in) and the tables of the meta database (the dispenser's wiring, stwiring.cpp).
// Generated by tools/xpcomplusdata.pl (fixedmeta) from the x86 clbcatq.dll of the XP SP1 CD: do not edit,
// run the tool again. A row is cColumns cells of a pointer size: a DBTYPE_UI4 value, or a pointer to a
// string or a GUID (identifiers named by their first fields).
//

#include "sdtfxd.h"
#include "stdispenser.h"

EOT
  for my $e (@gorder) { my ($s, $g) = @$e; printf "static const GUID %s = %s;\n", $gn{$s}, ginit($g) }
  print "\n", @cm, "\n", @rows, "\n", @out;
}
sub cname { my $n = shift; $n =~ s/^g_a/g_c/; $n }

# ---------------------------------------------------------------------------------------------------
# schemablobs: the schemas of the storage engine (complib) that clbcatq.dll compiles in: COMReg 1.5, the
# schema of the RegDB (COMPLIBSCHEMABLOB at 76fd883c), and AppExp, the schema of an application export
# file (77027a28). A COMPLIBSCHEMABLOB is the schema's id and version (COMPLIBSCHEMA), its count of
# tables and flags, its read/write and read-only definitions (the same bytes in both) and its name heap.
sub schemablobs {
  print <<'EOT';
//
// schemablobs.cpp: the schemas of the COM+ catalog's .clb files that clbcatq.dll compiles in (the
// COMRegSchemaBlob and AppExpSchemaBlob of the COM+ tree, which no tree has; the XP tree has the COM+
// 1.0 ones, inetsrv\iis\config\src\inc\comregblobs.h and appexpblobs.h): COMReg 1.5 (the RegDB, with the
// partitions of COM+ 1.5: 21 tables) and AppExp (the application export files: 15 tables). Generated
// by tools/xpcomplusdata.pl (schemablobs) from the x86 clbcatq.dll of the XP SP1 CD (76fd883c,
// 77027a28): do not edit, run the tool again.
//

#include <windows.h>
#include <oledb.h>
#include "complib.h"
#include "icmprecs.h"

EOT
  for my $b ([0x76fd883c, 'COMReg'], [0x77027a28, 'AppExp']) {
    my ($a, $n) = @$b; my @f = map { dw($a + 4 * $_) } 0 .. 7;
    my ($psch, $tf, $prw, $cbrw, $pro, $cbro, $pnames, $cbnames) = @f;
    my $sid = guid(dw($psch)); my $ver = dw($psch + 4);
    printf "// SCHEMA_%s %s, version %d\nextern const GUID SCHEMA_%s = %s;\nextern const COMPLIBSCHEMA %sSchema = {&SCHEMA_%s, %d};\n\n", $n, gstr($sid), $ver, $n, ginit($sid), $n, $n, $ver;
    my $dump = sub { my ($p, $cb, $name) = @_; my $bytes = substr($d, off($p), $cb); my @o; my @x = unpack 'C*', $bytes;
      push @o, "static const BYTE ${name}[0x" . sprintf("%x", $cb) . "] =\n{\n";
      for (my $i = 0; $i < @x; $i += 20) { my $e = $i + 19 < $#x ? $i + 19 : $#x; push @o, "\t" . join(',', map { sprintf "0x%02X", $_ } @x[$i .. $e]) . ",\n" }
      push @o, "};\n\n"; @o };
    print $dump->($prw, $cbrw, "g_rg${n}SchemaData");
    die "the read/write and read-only definitions differ\n" unless $prw == $pro && $cbrw == $cbro;
    print $dump->($pnames, $cbnames, "g_rg${n}SchemaNames");
    printf "extern const COMPLIBSCHEMABLOB %sSchemaBlob =\n{\n\t&%sSchema, %d, 0x%x,\n\tg_rg%sSchemaData, sizeof(g_rg%sSchemaData),\n\tg_rg%sSchemaData, sizeof(g_rg%sSchemaData),\n\tg_rg%sSchemaNames, sizeof(g_rg%sSchemaNames)\n};\n\n",
      $n, $n, $tf & 0xffff, $tf >> 16, $n, $n, $n, $n, $n, $n;
  }
}
