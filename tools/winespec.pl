#!/usr/bin/perl
# The exports of a module of Wine (its .spec) as a module definition file of the linker:
#   winespec.pl NAME.spec LIBRARY > NAME.def
# A line of a .spec is "ORDINAL TYPE [-flags] NAME([ARGS]) [TARGET]": ORDINAL a number or @ (none),
# TYPE stdcall, cdecl, varargs, thiscall (functions), extern (data), stub (not implemented: left
# out) or equate; -private keeps the name out of the import library (PRIVATE), -noname exports by
# ordinal alone (NONAME), -arch= names the machines of an export (kept when ARM is one, or win32);
# TARGET is the routine of the module that implements the export, or MODULE.NAME, a forward.
use strict; use warnings;
my ($spec, $lib) = @ARGV;
my %importfrom;
(my $tab = $0) =~ s{[^/]*$}{wine/imports.txt};
if (open(my $t, "<", $tab)) { while (<$t>) { next if /^\s*(#|$)/; my ($m, $n, $d) = split; $importfrom{$n} = $d if lc $m eq lc $lib } close $t }
die "usage: winespec.pl NAME.spec LIBRARY\n" unless defined $lib;
open(my $f, "<", $spec) or die "$spec: $!\n";
print "LIBRARY $lib\n\nEXPORTS\n";
while (my $l = <$f>) {
    $l =~ s/\r?\n$//; $l =~ s/#.*$//; $l =~ s/^\s+|\s+$//g;
    next if $l eq "";
    my ($ord, $type, $rest) = $l =~ /^(\@|\d+)\s+(\S+)\s+(.*)$/ or next;
    next if $type eq "stub" || $type eq "equate";
    my (%flag, $arch);
    while ($rest =~ s/^-(\S+)\s+//) { my $x = $1; if ($x =~ /^arch=(.*)/) { $arch = $1 } else { $flag{$x} = 1 } }
    if (defined $arch) {
        my %a = map { $_ => 1 } split /,/, $arch;
        my $neg = grep { /^!/ } keys %a;
        next if $neg ? ($a{"!arm"} || $a{"!win32"}) : !($a{arm} || $a{win32});
    }
    my ($name, $target);
    if ($type eq "extern") { ($name, $target) = split " ", $rest }
    else { ($name, $target) = $rest =~ /^([^\s(]+)\s*\([^)]*\)\s*(\S+)?/ or next }
    next if $flag{register} || $flag{norelay} && 0;
    # (-import: a forward to the DLL that has the routine, tools/wine/imports.txt)
    $target = "$importfrom{$name}.$name" if $flag{import} && (!defined $target || $target eq "") && $importfrom{$name};
    my $e = "    $name";
    $e .= "=$target" if defined $target && $target ne "" && $target ne $name;
    $e .= " \@$ord" if $ord ne "\@";
    $e .= " NONAME" if $flag{noname} && $ord ne "\@";
    $e .= " DATA" if $type eq "extern";
    $e .= " PRIVATE" if $flag{private};
    print "$e\n";
}
