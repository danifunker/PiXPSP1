#!/bin/bash
# rbpull.sh DEST [PATH...]: copy files out of the Windows partition of the rig card (tmp/pi4/sd.img) with rb-cli
# (no loop device, no mount); without PATHs: the software and system hives, the event logs and the setup logs.
# rbpull.sh -put HOSTFILE /PATH: copy a host file into that partition. Only while no emulator runs on the image.
# Log: $PIXP_BUILD/logs/rbpull-DATE.log. RB_PART: the partition (default: the first NTFS one, counted by its row in rb-cli inspect: rb-cli numbers partitions by position, from 1).
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
I=$PIXP_BUILD/tmp/pi4/sd.img; L=$PIXP_BUILD/logs/rbpull-$(date +%Y%m%d-%H%M%S).log; mkdir -p $PIXP_BUILD/logs
say() { echo "$(date +%H:%M:%S) $*" | tee -a $L; }
p=$(cat $PIXP_BUILD/tmp/pi4/qemu.pid 2>/dev/null); [ -n "$p" ] && kill -0 $p 2>/dev/null && { say "an emulator ($p) runs on the image: stop"; exit 1; }
N=${RB_PART:-$(rb-cli inspect $I 2>> $L | awk '/^ *[0-9]+ / { n++; if (tolower($0) ~ /ntfs/) { print n; exit } }')}
[ -n "$N" ] || { say "no NTFS partition found (rb-cli inspect): set RB_PART"; rb-cli inspect $I 2>&1 | tee -a $L; exit 1; }
if [ "$1" = -put ]; then
  rb-cli put $I@$N "$2" "$3" >> $L 2>&1; rc=$?; say "put $2 -> @$N:$3 rc=$rc"; exit $rc
fi
D=$1; shift; mkdir -p $D
[ $# -gt 0 ] || set -- /WINDOWS/system32/config/software /WINDOWS/system32/config/system /WINDOWS/system32/config/AppEvent.Evt \
  /WINDOWS/system32/config/SysEvent.Evt /WINDOWS/setupapi.log /WINDOWS/setuperr.log /WINDOWS/setupact.log /WINDOWS/iis6.log
rc=0
for f; do rb-cli get $I@$N "$f" "$D/$(basename "$f")" >> $L 2>&1; r=$?; say "get @$N:$f rc=$r $(stat -c %s "$D/$(basename "$f")" 2>/dev/null)"; [ $r = 0 ] || rc=1; done
exit $rc
