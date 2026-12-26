#!/usr/bin/perl
# xpsfclist.pl HEADER FILES > HEADER': the list of protected files of System File Protection for ARM, of
# XP's list for x86 (base\subsys\sm\sfc\files\<language>\x86_wks.h, x86_per.h): the entries whose file the
# setup source of the port has (FILES: a name on each line, as build/make-card.sh writes
# card-files.txt of the build tree; build/make-xpsfclist.sh runs this). At the end of GUI setup the service copies every protected file from the
# source into system32\dllcache when the volume has the room; with XP's own list a Pi 3A+ spent more than nine
# minutes there on a thousand files the card does not have, each logged "could not be copied into the DLL
# cache" (2026-11-25). An array left without an entry is given ntdll.dll, so that it is not empty.
use strict; use warnings;
my ($hdr, $files) = @ARGV;
die "usage: xpsfclist.pl HEADER FILES\n" unless defined $files;
open(my $f, "<", $files) or die "xpsfclist: $files: $!\n";
my %have = map { s/[\r\n]+//g; (lc $_, 1) } <$f>;
open(my $h, "<:raw", $hdr) or die "xpsfclist: $hdr: $!\n";
my ($kept, $all, $inarray, $n) = (0, 0, 0, 0);
print "// Made by tools/xpsfclist.pl of $1: the entries whose files the setup source of the port has.\r\n" if $hdr =~ m{([^/]+)$};
while (my $l = <$h>) {
    $l =~ s/[\r\n]+$//;
    if ($l =~ /^\s*\{\s*(NULL|L"((?:[^"\\]|\\.)*)")\s*,\s*L"((?:[^"\\]|\\.)*)"/) {
        my ($src, $path) = ($2, $3); $all++;
        (my $name = $path) =~ s/.*\\\\//;
        # (an entry with a source name is of the file of that name on the source: the 32 xpsp1res.dll of
        # system32\mui\<language> are spra0401.dll ..., scripto.dll of inetsrv is EXCH_scripto.dll; kept by the
        # name of the target alone they were 33 of the 34 files not copied in run 40)
        next unless defined $src ? $have{lc $src} : $have{lc $name};
        $kept++; $n++;
    } elsif ($l =~ /^\s*\{\s*$/) { $inarray = 1; $n = 0 }
    elsif ($l =~ /^\s*\};/) {
        print "    {NULL, L\"%systemroot%\\\\system32\\\\ntdll.dll\", NULL},\r\n" if $inarray && $n == 0;
        $inarray = 0;
    }
    print "$l\r\n";
}
print STDERR "   $hdr: $kept of $all entries\n";
