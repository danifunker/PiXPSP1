#!/usr/bin/perl
# xpmiscaudit.pl LIST IMAGEDIR PORTED XPTREE: the MISCFILES of the components of LIST whose copy in IMAGEDIR
# (obj/xp/image) is not the file of the component: the version of the port first, then the tree's. Until
# 2026-11-27 make-xplib.sh never placed a changed MISCFILES file again, so obj/xp/image could hold the file of
# XP beside an image of the port (evtgprov.mof of XP with the EvTgProv.dll and eventtriggers of Server 2003:
# "CmdTriggerConsumer class is not registered with WMI"). Prints "COMPONENT FILE" for each; names with a macro
# in them are not looked at. build-xp.sh misc runs it and builds what it names again with TAKE=1.
use strict;
my ($list, $img, $ported, $xp) = @ARGV;
my %have; opendir(my $d, $img) or die "$img: $!"; $have{lc $_} = $_ for readdir $d; closedir $d;
open(my $l, '<', $list) or die "$list: $!";
my %seen;
while (my $c = <$l>) {
  $c =~ s/\s*#.*//; $c =~ s/^\s+|\s+$//g; next unless length $c; ($c) = split ' ', $c; next if $seen{$c}++;
  my @dirs = grep { -d } ("$ported/$c", "$xp/$c"); next unless @dirs;
  my $src; for my $dd (@dirs) { for my $n ('sources', 'SOURCES') { if (-f "$dd/$n") { $src = "$dd/$n"; last } } last if $src }
  next unless $src;
  open(my $s, '<', $src) or next; local $/; my $t = <$s>; close $s;
  $t =~ s/\r//g; $t =~ s/\\\n/ /g;
  my @m; while ($t =~ /^\s*MISCFILES\s*=\s*(.*)$/mg) { push @m, split ' ', $1 }
  for my $m (@m) {
    next if $m =~ /\$\(/; (my $rel = $m) =~ s{\\}{/}g;
    my $f; for my $dd (@dirs) { if (-f "$dd/$rel") { $f = "$dd/$rel"; last } }
    next unless $f; (my $b = lc $rel) =~ s{.*/}{};
    my $e = $have{$b} or next;
    next if -s $f == -s "$img/$e" && system('cmp', '-s', $f, "$img/$e") == 0;
    print "$c $rel\n";
  }
}
