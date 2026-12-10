#!/usr/bin/perl
# txtcopy.pl TXTSETUP.SIF SOURCEDIR WINDOWSDIR ARCH
#
# What text setup does with the files of its source, for the test rig that
# starts GUI setup without it: every file [SourceDisksFiles] (and
# [SourceDisksFiles.ARCH]) of TXTSETUP.SIF gives a directory of
# [WinntDirectories] and does not mark "do not copy" (3) for a new
# installation goes there, under the new name if the line has one. A file
# the source lacks is counted, not an error; one that is in place already and the same
# (the rig staged it) is left.
use strict; use File::Copy; use File::Path qw(make_path);
my ($sif, $src, $win, $arch) = @ARGV; die "usage\n" unless defined $arch;
my (%dir, %line, $sec);
open my $f, '<', $sif or die "$sif: $!\n";
while (<$f>) {
    s/\r?\n$//; next if /^\s*(;|$)/;
    if (/^\s*\[(.*?)\]/) { $sec = lc $1; next }
    next unless defined $sec && /^\s*("[^"]*"|[^=\s]+)\s*=\s*(.*?)\s*$/;
    my ($k, $v) = ($1, $2); $k =~ s/"//g;
    if ($sec eq 'winntdirectories') { $v =~ s/"//g; $dir{$k} = $v }
    elsif ($sec eq 'sourcedisksfiles') { $line{lc $k} //= $v }
    elsif ($sec eq "sourcedisksfiles.$arch") { $line{lc $k} = $v }
}
close $f;
my %have; opendir my $d, $src or die "$src: $!\n"; $have{lc $_} = $_ for readdir $d; closedir $d;
my ($n, $kept, $absent, $moved, @absent) = (0, 0, 0, 0);
for my $name (sort keys %line) {
    my @v = map { s/^\s+|\s+$//g; s/"//g; $_ } split /,/, $line{$name}, -1;
    my ($code, $inst, $new) = ($v[7] // '', $v[9] // '', $v[10] // '');
    next if $code eq '' || $inst eq '3' || !defined $dir{$code} || $dir{$code} =~ /%/;
    if (!$have{$name}) { $absent++; push @absent, $name; next }
    (my $sub = $dir{$code}) =~ tr#\\#/#; $sub =~ s#^/+##;
    my $to = $sub eq '' ? $win : "$win/$sub"; make_path($to) unless -d $to;
    my $as = $new ne '' ? $new : $name;
    # (and not in system32 as well, where the rig stages every image flat before this: a second fastprox.dll
    # there was the one wbemcore.dll loaded by name, while COM loaded and initialized that of system32\wbem,
    # and WMI made no repository (GAPS.md, 2026-12-10). Text setup puts a file in one place.)
    if (lc $sub ne "system32" && $sub ne "" && opendir my $t2, "$win/system32") {
        for (grep { lc $_ eq lc $as } readdir $t2) { unlink "$win/system32/$_"; $moved++ }
        closedir $t2;
    }
    # (one in place under that name in any case is replaced when the source differs in size or is newer: the
    # directories of the rig outlive a run, and a DLL built again was not to stay the old one in wbem or ime)
    my ($there) = (); if (opendir my $t, $to) { ($there) = grep { lc $_ eq lc $as } readdir $t; closedir $t }
    if (defined $there) {
        my @s = stat "$src/$have{$name}"; my @d = stat "$to/$there";
        if (@s && @d && $s[7] == $d[7] && $s[9] <= $d[9]) { $kept++; next }
        unlink "$to/$there";
    }
    copy("$src/$have{$name}", "$to/$as") or die "$to/$as: $!\n"; $n++;
}
print "txtcopy: $n files placed, $kept in place already, $absent not in the source, $moved taken out of system32\n";
print "absent: $_\n" for @absent;
