#!/usr/bin/perl
# The components to try for the files setup copies and the card lacks (SETUP-GAPS.txt names, for each file,
# the directories of the tree that make an image of that name): one component for a file, and none at all
# where building would be a mistake. Written after the first run of "build-xp.sh gaps" (2026-11-25), which
# took the first directory named: rpcrt4.dll was built from com/rpc/runtime/dll/chicago (Windows 95) over
# the good one, msi.dll from its "legacy" directory, and a failed build of com/ole32/dll/chicago removed
# ole32.dll.
#   - a file whose image is in obj/xp/image, whole (no unresolved names), is no gap: nothing is built for it
#   - the directories of other systems and machines are never taken (chicago, win95, win9x, ansi, nt4,
#     wow6432, win2k, memphis, legacy, old, and the machine directories)
#   - of several left, the one of this system (daytona, winnt, nt, unicode, whistler, new); if that does
#     not leave one, the file is named on standard error for a person to choose, and nothing is built
#   - a component whose image another component of the list already makes is not taken
#
#   xpgapcomps.pl TREE LIST            the components, one a line
#   xpgapcomps.pl TREE LIST -v         "component<TAB>file" lines
use strict; use warnings;
my ($w, $list, $v) = @ARGV;
die "usage: xpgapcomps.pl TREE LIST [-v]\n" unless defined $list;
my $bad = qr{(^|/)(chicago|win95|win9x|w9x|ansi|nt4|wow6432|win2k|memphis|legacy|old|dos|win16|i386|ia64|alpha|axp64|amd64)(/|$)}i;
# (base/win32/fusion/oleaut32: a 13 KB oleaut32.dll of forwarders for an older system; in the list until
# 2026-11-26 it replaced the real oleaut32.dll and its import library in the full rebuild, and 32 images that
# take oleaut32 (shell32, shlwapi, userenv, advapi32) were linked with names unresolved and left off the card)
# (ds/security/gina/sunlogon: a test program whose TARGETNAME is winlogon; it replaced winlogon.exe the same day)
# (and Windows Update, all of enduser\windows.com: left out by the user, 2026-11-22 and again 2026-11-26)
my $never = qr{^(base/win32/fusion/oleaut32|ds/security/gina/sunlogon|enduser/windows\.com)(/|$)}i;
my $good = qr{(^|/)(daytona|winnt|nt|unicode|whistler|new|uni|nt5|xp)(/|$)}i;
my %ext = (DYNLINK => "dll", PROGRAM => "exe", PROGLIB => "exe", DRIVER => "sys", EXPORT_DRIVER => "sys", MINIPORT => "sys", GDI_DRIVER => "dll", HAL => "dll");
my (%out, %type);
open(my $t, "<", "$w/obj/xp/scan/targets.txt") or die "xpgapcomps: no obj/xp/scan/targets.txt\n";
while (<$t>) {
    chomp; my ($c, @f) = split /\t/; my %f = map { /^(\w+)=(.*)/ ? ($1, $2) : () } @f;
    next unless $f{TARGETTYPE}; $type{lc $c} = $f{TARGETTYPE};
    my $e = $ext{$f{TARGETTYPE}} or next; $e = $f{TARGETEXT} if $f{TARGETEXT} && $f{TARGETEXT} !~ /^lib$/i;
    $out{lc $c} = lc "$f{TARGETNAME}.$e" if defined $f{TARGETNAME} && length $f{TARGETNAME};
}
my (%in, %made);
open(my $l, "<", $list) or die "xpgapcomps: $list: $!\n";
while (<$l>) { chomp; next unless length; $in{lc $_} = 1; $made{$out{lc $_}} = $_ if $out{lc $_} }
my %have; if (opendir(my $d, "$w/obj/xp/image")) { for (readdir $d) { $have{lc $_} = $_ } }
sub whole { my $f = lc shift; my $i = $have{$f} or return 0; return 0 unless -s "$w/obj/xp/image/$i"; (my $u = $f) =~ s/\.[^.]*$/.unresolved/; return !($have{$u} && -s "$w/obj/xp/image/$have{$u}") }
my (%seen, @pick);
open(my $g, "<", "$w/SETUP-GAPS.txt") or die "xpgapcomps: no SETUP-GAPS.txt\n";
while (<$g>) {
    next if /^#/; my ($f, @cs) = split; next unless defined $f && @cs;
    next if whole($f);
    @cs = grep { $type{lc $_} && $_ !~ $bad && $_ !~ $never } @cs;
    next unless @cs;
    if (@cs > 1) { my @p = grep { $_ =~ $good } @cs; @cs = @p if @p }
    if (@cs > 1) { print STDERR "to choose: $f\t@cs\n"; next }
    my $c = $cs[0];
    next if $in{lc $c};
    if (my $o = $out{lc $c}) { if ($made{$o}) { print STDERR "already made by $made{$o}: $f ($c)\n"; next } }
    push @pick, [$c, $f] unless $seen{lc $c}++;
}
print $v ? "$_->[0]\t$_->[1]\n" : "$_->[0]\n" for @pick;
