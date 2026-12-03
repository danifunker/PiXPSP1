#!/usr/bin/perl
# xpstartmenu.pl DIR OUTDIR: the Start menu of programs put on the setup card to try (the directory
# EXTRA of build/make-xpsetupcard.sh, whose content goes to the root of the card): for each program
# under DIR, a shortcut in a group of the Start menu of all users, made when the system is installed.
# Written as XP's setup takes such additions: OUTDIR is the $OEM$ directory of the installation
# source, with
#   pintapps.inf   a setup INF whose [DefaultInstall] names a ProfileItems section for each program
#                  (the name of the shortcut, its group, the program by the root of the system
#                  drive, directory id 24, and its directory as the working directory);
#   CMDLINES.TXT   the command that installs it, which setup runs before the first logon:
#                  rundll32 setupapi,InstallHinfSection DefaultInstall 128 .\pintapps.inf
# The groups: "PiNT Games" for what is in a directory named GAMES, "PiNT Apps" for the rest, and
# "PiXP Games", "PiXP Apps" for what is under PIXPPORTS (the
# programs are builds for NT 4.0 on ARM, of PINT and of ports for it). The name of a shortcut is
# that of its program, as its file has it.
use strict; use warnings;
my ($dir, $out) = @ARGV;
die "usage: xpstartmenu.pl DIR OUTDIR\n" unless defined $out && -d $dir;
my @exe;
sub walk { my $d = shift; opendir(my $h, "$dir/$d") or return; for my $e (sort readdir $h) { next if $e =~ /^\./; my $p = $d eq '' ? $e : "$d/$e"; if (-d "$dir/$p") { walk($p) } elsif ($e =~ /\.exe$/i) { push @exe, $p } } }
walk('');
exit 0 unless @exe;
my (%seen, @item);
for my $p (@exe) {
    my @part = split m{/}, $p; my $file = pop @part;
    (my $name = $file) =~ s/\.exe$//i;
    # (the ports of the pixpports repository, built for this system, have groups of their own: the user,
    # 2026-12-02, did not find them among the programs of PiNT)
    my $whose = (@part && lc $part[0] eq 'pixpports') ? 'PiXP' : 'PiNT';
    my $group = $whose . ((grep { lc $_ eq 'games' } @part) ? ' Games' : ' Apps');
    # (two programs of one name in a group: the directory of the second with it)
    $name .= " ($part[-1])" if $seen{lc "$group/$name"}++ && @part;
    push @item, [$name, $group, join('\\', @part), $file];
}
mkdir $out unless -d $out;
my ($mk) = grep { "$_->[2]$_->[3]" !~ / / } @item;
my $mark = $mk ? (length $mk->[2] ? "$mk->[2]\\" : '') . $mk->[3] : '';
open(my $i, '>:raw', "$out/pintapps.inf") or die "xpstartmenu: $out/pintapps.inf: $!\n";
my $n = 0; my @sec = map { 'Item' . ++$n } @item;
print $i "; The Start menu groups of the programs put on the setup card to try (tools/xpstartmenu.pl).\r\n";
print $i "[Version]\r\nSignature=\"\$Windows NT\$\"\r\n\r\n[DefaultInstall]\r\nProfileItems=", join(',', @sec), "\r\n";
# ([SetupInstall] is what GUI setup installs with the INFs of the components, [Infs.Always] of syssetup.inf
# (build/make-xpsetupcard.sh): a RunOnce command that installs [DefaultInstall] from the inf directory, which
# setup runs with the other RunOnce commands at its end, in a process of its own. Not the ProfileItems
# themselves: in the step of the component INFs the shortcut of a ProfileItems section is not made, for
# ie.inf, dfrg.inf, sr.inf and the others as for this one, GAPS.md.)
print $i "\r\n[SetupInstall]\r\nAddReg=SetupInstall.RunOnce\r\n\r\n[SetupInstall.RunOnce]\r\n",
    "HKLM,\"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce\",\"PiNT Start menu\",,\"cmd /c for %%d in (C D E F G H) do if exist %%d:\\$mark (echo DRV=\"\"%%d:\"\">>%17%\\pintapps.inf&rundll32 setupapi,InstallHinfSection DefaultInstall 128 %17%\\pintapps.inf)\"\r\n";
# (the programs are on the first partition of the card, which is the system drive only when Windows was
# installed there: with Windows on a partition of its own they are on another letter. So the command looks
# for the first program on each drive and gives the INF the drive it is on, the string DRV of the [Strings]
# section the INF ends with, before it installs the section; the shortcuts are by absolute path, id -1.)
# (A RunOnce command is cut at 260 characters: the first form of this one, with quotes and a guard file, was
# longer, and card78 installed with no group at all. The mark is a program whose path has no space.)
for my $k (0 .. $#item) {
    my ($name, $group, $sub, $file) = @{$item[$k]};
    print $i "\r\n[$sec[$k]]\r\nName=\"$name\"\r\nSubDir=\"$group\"\r\nCmdLine=-1,\"%DRV%\\$sub\",\"$file\"\r\nWorkingDir=-1,\"%DRV%\\$sub\"\r\n";
}
print $i "\r\n[Strings]\r\n";
close $i;
open(my $c, '>:raw', "$out/CMDLINES.TXT") or die "xpstartmenu: $out/CMDLINES.TXT: $!\n";
print $c "[Commands]\r\n\"rundll32 setupapi,InstallHinfSection DefaultInstall 128 .\\pintapps.inf\"\r\n";
close $c;
print "   Start menu: ", scalar(@item), " programs in ", join(' and ', do { my %g; grep { !$g{$_}++ } map { $_->[1] } @item }), " (\$OEM\$\\pintapps.inf)\n";
