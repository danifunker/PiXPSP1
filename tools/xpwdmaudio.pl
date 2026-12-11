#!/usr/bin/perl
# The wdmaudio.inf of the CD without the two software devices of the WDM audio stack that no tree has the
# source of: aec.sys, the acoustic echo canceller, and the kernel dmusic.sys, the DLS synthesizer. The INF
# registers both (a model line each, and RunOnce lines that make their device interfaces); their
# installation then fails for the missing file, a "Files Needed" box for aec.sys stands at the logon and
# holds every device installation after it, and sysaudio, which opens every audio interface when it starts,
# waits for a device that never comes: the logon hung with a sound card present (ARM64, 2026-12-11; GAPS.md,
# "Sound plays"). Their sections stay, named by nothing.
#   xpwdmaudio.pl INF...      each INF that has the lines is rewritten in place; says which
use strict; use warnings;
for my $f (@ARGV) {
    open(my $h, "<:raw", $f) or next; local $/; my $t = <$h>; close $h;
    my $n = 0;
    $n += ($t =~ s/^%WDM_(?:AEC|DMUSIC)\.DeviceDesc%[^\n]*\n//mg);
    $n += ($t =~ s/^HKLM,%RunOnce%,"WDM_(?:AEC|DMUSIC)[0-9]"[^\n]*\n//mg);
    next unless $n;
    open($h, ">:raw", $f) or die "$f: $!\n"; print $h $t; close $h;
    print "$f: $n lines of aec.sys and dmusic.sys taken out\n";
}
