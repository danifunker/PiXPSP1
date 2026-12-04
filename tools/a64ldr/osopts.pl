#!/usr/bin/perl
# osopts.pl DESCRIPTION ESPGUID ESPSTART ESPSECTORS LOADER SYSGUID SYSSTART SYSSECTORS PATH OPTIONS
# Prints, in hexadecimal, a boot entry of the firmware (the value of a Boot#### variable, EFI_LOAD_OPTION) that
# starts XP's loader the way IA64's firmware does: the loader's file on the EFI system partition, and as the
# entry's optional data the options of Windows (WINDOWS_OS_OPTIONS, ntexapi.h) as the loader reads them from
# the entry it was started by (boot\efi\envvar.c): the load options, and the system's directory as an EFI
# device path. Both partitions are named as partitions 1 and 2 of a GUID partition table, by their GUIDs.
use strict;
my ($desc, $eguid, $estart, $esectors, $loader, $sguid, $sstart, $ssectors, $path, $options) = @ARGV;
my $wide = sub { pack('v*', unpack('C*', $_[0]), 0) };
my $dp = sub {
    my ($number, $guid, $start, $sectors, $file) = @_;
    my @g = $guid =~ /^([0-9a-f]{8})-([0-9a-f]{4})-([0-9a-f]{4})-([0-9a-f]{4})-([0-9a-f]{12})$/i or die "osopts: GUID?\n";
    my $hd = pack('V Q< Q<', $number, $start, $sectors) . pack('V v v', hex $g[0], hex $g[1], hex $g[2]) . pack('H4 H12', $g[3], $g[4]) . pack('C C', 2, 2);
    my $name = $wide->($file);
    pack('C C v', 4, 1, 4 + length $hd) . $hd . pack('C C v', 4, 4, 4 + length $name) . $name . pack('C C v', 0x7f, 0xff, 4);
};
my $sys = $dp->(2, $sguid, $sstart, $ssectors, $path);
my $fp = pack('V V V', 1, 12 + length $sys, 4) . $sys;              # FILE_PATH, FILE_PATH_TYPE_EFI
my $opt = $wide->($options);
$opt .= "\0" x (-(20 + length $opt) % 4);
my $os = "WINDOWS\0" . pack('V V V', 1, 20 + length($opt) + length($fp), 20 + length $opt) . $opt . $fp;
my $esp = $dp->(1, $eguid, $estart, $esectors, $loader);
print unpack('H*', pack('V v', 1, length $esp) . $wide->($desc) . $esp . $os), "\n";    # LOAD_OPTION_ACTIVE
