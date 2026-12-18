#!/bin/bash
# desktop.sh TAG [SECONDS]: waits until the screen is the desktop (the wallpaper: mean colour about 97 130 144),
# at most SECONDS (default 1200); status 1 if a dialog came first or the time passed
. "$(dirname "$0")/env.sh"
tag=$1; limit=${2:-1200}; t0=$(date +%s)
while [ $(( $(date +%s) - t0 )) -lt $limit ]; do
  mon "screendump $SHOTS/desk$VM.ppm" 0.5; sleep 0.5
  set -- $(perl $VMD/look.pl $SHOTS/desk$VM.ppm)
  if [ "${2:-0}" -ge 85 ] && [ "${2:-0}" -le 125 ] && [ "${3:-0}" -ge 118 ] && [ "${3:-0}" -le 150 ] && [ "${4:-0}" -ge 125 ] && [ "${4:-0}" -le 175 ] && [ "${1:-0}" -lt 8 ]; then rm -f $SHOTS/desk$VM.ppm; echo "$(date +%H:%M:%S) vm$VM desktop"; exit 0; fi
  sleep 10
done
rm -f $SHOTS/desk$VM.ppm; bash $VMD/shot.sh $tag-nodesktop > /dev/null; echo "$(date +%H:%M:%S) vm$VM no desktop: shots/$tag-nodesktop.png"; exit 1
