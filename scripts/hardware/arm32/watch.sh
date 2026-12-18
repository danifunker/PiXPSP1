#!/bin/bash
# watch.sh NAME [SECONDS]: looks at the screen every 15 s and returns with shots/NAME.png as soon as it shows
#   DIALOG   a window in the face colour of XP over the middle (a wizard page that waits, an error box)
#   CHANGED  another kind of screen (setup's blue, black, the logon, the desktop)
#   TIME     SECONDS passed (default 300) with neither
# (written again 2026-11-29 from the session's record of 2026-11-27, after a copy over it: later changes are lost)
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
. "$(dirname "$0")/env.sh"
n=$1; secs=${2:-300}; t0=$(date +%s); first=
while :; do
  mon "screendump $SHOTS/watch$VM.ppm" 0.5; sleep 0.5
  set -- $(perl $VMD/look.pl $SHOTS/watch$VM.ppm); grey=${1:-0}; col="${2:-0} ${3:-0} ${4:-0}"
  [ -n "$first" ] || first=$col
  why=; [ "$grey" -ge 8 ] && why="DIALOG (grey $grey%)"
  if [ -z "$why" ]; then set -- $first $col; d=$(( ($1>$4?$1-$4:$4-$1) + ($2>$5?$2-$5:$5-$2) + ($3>$6?$3-$6:$6-$3) )); [ $d -ge 60 ] && why="CHANGED (rgb $first -> $col )"; fi
  [ -z "$why" ] && [ $(( $(date +%s) - t0 )) -ge $secs ] && why="TIME"
  if [ -n "$why" ]; then bash $VMD/shot.sh $n > /dev/null; echo "$(date +%H:%M:%S) vm$VM $why -> shots/$n.png"; rm -f $SHOTS/watch$VM.ppm; exit 0; fi
  sleep 14
done
