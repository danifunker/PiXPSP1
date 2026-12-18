#!/bin/bash
# wiz.sh [SECONDS]: answers the pages of XP's GUI setup wizard, and nothing else. A page is known by the picture
# of its title band (look.pl), as run 42 showed them; a window in the face colour of XP that is none of them (an
# error box, a prompt for a file, a changed page) stops this with shots/wiz-vmN-stop.png and no key pressed.
#   Regional and Language Options: Enter      Personalize Your Software: User, Enter
#   Computer Name and Administrator Password: Enter      Date and Time Settings: Enter
#   Networking Settings: Enter (typical)      Workgroup or Computer Domain: Enter (WORKGROUP), and the end
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
. "$(dirname "$0")/env.sh"
limit=${1:-4200}; t0=$(date +%s); last=
look() { mon "screendump $SHOTS/wiz$VM.ppm" 0.5; sleep 0.5; perl $VMD/look.pl $SHOTS/wiz$VM.ppm; }
while [ $(( $(date +%s) - t0 )) -lt $limit ]; do
  set -- $(look); grey=${1:-0}; sig=${5:-}
  if [ "$grey" -lt 8 ]; then last=; sleep 10; continue; fi
  if [ "$sig" = "$last" ]; then sleep 6; last=; continue; fi
  case $sig in
    17cd995b54b996eb88ffac13a0f6d46a) echo "$(date +%H:%M:%S) Regional and Language Options: Next"; bash $VMD/keys.sh ret ;;
    9206d3636a61072f200925465d98b860) echo "$(date +%H:%M:%S) Personalize Your Software: User, Next"; bash $VMD/keys.sh shift-u s e r ret ;;
    5dcad776614becc97ff026abe4480983) echo "$(date +%H:%M:%S) Computer Name and Administrator Password: Next"; bash $VMD/keys.sh ret ;;
    7ce85f08576bf2f3e20e34c3639ab9f6) echo "$(date +%H:%M:%S) Date and Time Settings: Next"; bash $VMD/keys.sh ret ;;
    34147705f715e78fd97e542f5a54b91c) echo "$(date +%H:%M:%S) Networking Settings: Next"; bash $VMD/keys.sh ret ;;
    7f95625ddce3d721266a1e0427d89161) echo "$(date +%H:%M:%S) Workgroup or Computer Domain: Next"; bash $VMD/keys.sh ret; rm -f $SHOTS/wiz$VM.ppm; echo "wizard pages answered"; exit 0 ;;
    *) sleep 4; set -- $(look); if [ "${5:-}" = "$sig" ]; then bash $VMD/shot.sh wiz-vm$VM-stop > /dev/null; echo "$(date +%H:%M:%S) STOPPED: a window that is no known page (grey $grey%, $sig): shots/wiz-vm$VM-stop.png; no key pressed"; rm -f $SHOTS/wiz$VM.ppm; exit 2; fi; continue ;;
  esac
  last=$sig; sleep 8
done
echo "$(date +%H:%M:%S) time over"; exit 1
