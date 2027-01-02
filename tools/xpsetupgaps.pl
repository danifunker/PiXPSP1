#!/usr/bin/perl
# The files text setup copies that the setup card does not carry yet (code the port has not built,
# or built with names still unresolved; data the CD lacks): setup stops at each ("Setup cannot copy
# the file"), so the card's TXTSETUP.SIF leaves them out of [SourceDisksFiles], and they are listed
# here instead, each with the component of the tree that makes it, where known: the list to work off.
#   xpsetupgaps.pl SIF SOURCEDIR COMPONENTS OUT.SIF GAPS.txt
# COMPONENTS: "name<TAB>components" lines (pixp-build/xpcd/report/code-components2.txt), may be missing.
use strict; use warnings;
my ($sif, $src, $comp, $out, $gaps) = @ARGV;
die "usage: xpsetupgaps.pl SIF SOURCEDIR COMPONENTS OUT.SIF GAPS.txt\n" unless defined $gaps;
my %have; opendir(my $d, $src) or die "$src: $!\n"; $have{lc $_} = 1 for readdir $d; closedir $d;
my %c; if (open(my $h, "<", $comp)) { while (<$h>) { chomp; my ($n, $p) = split /\t/; $c{lc $n} = $p // "" } close $h }
open(my $i, "<:raw", $sif) or die "$sif: $!\n";
open(my $o, ">:raw", $out) or die "$out: $!\n";
my ($sec, %gap) = ("");
while (my $l = <$i>) {
    (my $t = $l) =~ s/\r?\n$//; $t =~ s/^\s+//;
    if ($t =~ /^\[(.+)\]\s*$/) { $sec = lc $1 }
    elsif ($sec =~ /^sourcedisksfiles(\.(arm(64)?|riscv64))?$/ && $t =~ /^("[^"]*"|[^=;]+?)\s*=\s*(.*)$/) {
        my ($k, $v) = ($1, $2); $k =~ s/^"|"$//g; $v =~ s/\s*;.*$//;
        my @f = map { s/^\s+|\s+$//gr } split(/,/, $v, -1);
        $k = "\"$k\"" if $k =~ /[\s,=]/; my $opt = $f[9] // "";
        if ($opt ne "" && $opt != 3 && !$have{lc $k}) {
            # (the line stays, for what setup looks up by name, autochk.exe; its upgrade and new
            # install codes say not to copy it: 3)
            $gap{lc $k} = 1; @f[8, 9] = (3, 3);
            $l = "$k = " . join(",", map { $_ // "" } @f) . "\r\n";
        }
    }
    print $o $l;
}
close $o;
open(my $g, ">", $gaps) or die "$gaps: $!\n";
print $g "# The files XP's text setup copies that the port does not have yet (build/make-card.sh marks\n",
         "# them not to be copied in the card's TXTSETUP.SIF): the file, and the component of the XP tree that builds it.\n",
         "# ", scalar(keys %gap), " files\n";
printf $g "%-24s %s\n", $_, $c{$_} // "" for sort keys %gap;
close $g;
print "   ", scalar(keys %gap), " files setup would copy are not on the card: marked not to copy in TXTSETUP.SIF, listed in SETUP-GAPS.txt\n";
