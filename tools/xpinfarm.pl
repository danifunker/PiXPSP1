#!/usr/bin/perl
# An INF of the CD given its source disks for ARM. The CD's INFs that carry their own source disks name them
# for x86, ia64 and amd64 ([SourceDisksNames.x86] ...), and setupapi on ARM, which reads [SourceDisksNames.arm]
# or the undecorated section, then finds no source for any file of the INF: "Setup was unable to build the
# list of files to copy for ... The specific error code is 0x7b" (iis.inf on a Pi, 2026-11-26; fp40ext.inf and
# ntprint.inf are the same). Such an INF gets
#   [SourceDisksNames.arm]   each disk of the x86 section, its files loose in \arm of the card (no cabinet)
#   [SourceDisksFiles.arm]   the x86 list, where the INF has no list for all processors
# so that what it copies is looked for, file by file, and a file the port has not built is reported as that
# file (tools/xpinfaudit.pl lists them), not as an INF without a source.
#   xpinfarm.pl INF...       each INF that needs it is rewritten in place (its encoding kept); says which
use strict; use warnings;
# (XPINF_ARCH=arm64: the same for the ARM64 port, whose setupapi reads the sections named .arm64 and whose source
# is in \arm64)
my $A = $ENV{XPINF_ARCH} || "arm";
for my $f (@ARGV) {
    open(my $h, "<:raw", $f) or next; local $/; my $t = <$h>; close $h;
    my $u16 = $t =~ /^\xff\xfe/;
    if ($u16) { require Encode; $t = Encode::decode("UTF-16LE", substr($t, 2)) }
    my (%sec, $cur);
    for my $l (split /\r?\n/, $t) {
        if ($l =~ /^\s*\[([^\]]+)\]/) { $cur = lc $1; $cur =~ s/^\s+|\s+$//g; $sec{$cur} //= []; next }
        push @{ $sec{$cur} }, $l if defined $cur && $l !~ /^\s*(;|$)/;
    }
    my $add = "";
    if ($sec{"sourcedisksnames.x86"} && !$sec{"sourcedisksnames"} && !$sec{"sourcedisksnames.$A"}) {
        $add .= "\r\n; (PiXP, tools/xpinfarm.pl: the disks of the x86 section, their files loose in \\$A of the card)\r\n[SourceDisksNames.$A]\r\n";
        for my $l (@{ $sec{"sourcedisksnames.x86"} }) {
            next unless $l =~ /^\s*([^=\s]+)\s*=\s*([^,]*)/;
            my ($id, $desc) = ($1, $2); $desc =~ s/\s+$//;
            # (a disk that is a cabinet the card has beside the INF stays that cabinet: IIS6.CAB of iis.inf,
            # which the card carries with its data alone, tools/xpcabdata.pl; "Setup cannot copy the file
            # IIS_adsutil.vbs" on a Pi, 2026-11-29, when its 2,564 files were looked for loose)
            my $cab = $l =~ /^[^=]+=\s*[^,]*,\s*"?([^",\s]+\.cab)"?\s*,/i ? $1 : "";
            if ($cab ne "") { (my $dir = $f) =~ s{[^/]*$}{}; $dir = "." if $dir eq ""; opendir(my $dh, $dir); my ($have) = grep { lc $_ eq lc $cab } readdir $dh; closedir $dh; $cab = "" unless $have }
            $add .= $cab ne "" ? "$id = $desc,\"$cab\",,\\$A\r\n" : "$id = $desc,,,\\$A\r\n";
        }
    }
    if ($sec{"sourcedisksfiles.x86"} && !$sec{"sourcedisksfiles"} && !$sec{"sourcedisksfiles.$A"}) {
        $add .= "\r\n; (PiXP, tools/xpinfarm.pl: the files of the x86 section)\r\n[SourceDisksFiles.$A]\r\n" . join("", map { "$_\r\n" } @{ $sec{"sourcedisksfiles.x86"} });
    }
    next unless length $add;
    $t .= "\r\n" unless $t =~ /\n$/; $t .= $add;
    open(my $o, ">:raw", $f) or die "xpinfarm: $f: $!\n";
    if ($u16) { print $o "\xff\xfe", Encode::encode("UTF-16LE", $t) } else { print $o $t }
    close $o; (my $b = $f) =~ s{.*/}{}; print "   $b: source disks for ARM added\n";
}
