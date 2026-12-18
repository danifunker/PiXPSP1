#!/bin/bash
# install.sh NAME: a whole installation in the QEMU of this slot from the setup card (obj/xp/xp-setup-sd.img,
# or CARD=): the card copied to the slot's disk, text setup driven by the keyboard (Enter, F8, Enter, Enter), the
# pages of the wizard answered by wiz.sh, the processes sampled from then on (scratch/NAME-samp.log), and the
# run watched to the desktop: one line for each change of the screen; ends at the desktop (status 0), at a dialog
# the wizard driver does not know or one after it (status 2, the screen left as it is), or after 2 hours (1).
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
. "$(dirname "$0")/env.sh"
n=$1; L=$PIXP_LOGS/arm32; mkdir -p $L
bash $VMD/kill.sh; sleep 1
cp --sparse=always ${CARD:-$P/work/RASPI/obj/xp/xp-setup-sd.img} $IMG || exit 1
# (the card image is 1 GB since 2026-11-29; the disk of the emulator is made 2 GB, the firmware grows the volume)
[ $(stat -c %s $IMG) -ge 2147483648 ] || truncate -s 2G $IMG
# (the card has a fixed first partition since 2026-11-29 and grows it only when config.txt says grow_volume=1:
# set here on the copy, or text setup finds 338 MB free on C: and waits at the list of partitions; GROW=0 leaves it)
if [ "${GROW:-1}" = 1 ]; then mcopy -n -o -i $IMG@@1M ::config.txt $P/scratch/config.$VM.txt && sed -i "s/^#grow_volume=1/grow_volume=1/" $P/scratch/config.$VM.txt && mcopy -o -i $IMG@@1M $P/scratch/config.$VM.txt ::config.txt; rm -f $P/scratch/config.$VM.txt; fi
bash $VMD/boot.sh || exit 1
echo "$(date +%H:%M:%S) vm$VM $n: text setup"
sleep 150; bash $VMD/keys.sh ret; sleep 25; bash $VMD/keys.sh f8; sleep 30; bash $VMD/keys.sh ret; sleep 30; bash $VMD/keys.sh ret
bash $VMD/wiz.sh 4200 > $L/$n-wiz.log 2>&1; w=$?
cat $L/$n-wiz.log
[ $w = 0 ] || { echo "$(date +%H:%M:%S) vm$VM $n: the wizard driver stopped ($w)"; exit 2; }
(bash $VMD/sampler.sh $L/$n-samp.log 4500 > /dev/null 2>&1 &)
# (the last page of the wizard is still on the screen for a moment after its key: not taken for a dialog)
sleep 90
t0=$(date +%s); i=0
while [ $(( $(date +%s) - t0 )) -lt 5400 ]; do
  i=$((i + 1)); r=$(bash $VMD/watch.sh $n-$(printf %02d $i) 600); echo "$r"
  case "$r" in
    *DIALOG*) echo "$(date +%H:%M:%S) vm$VM $n: a dialog: left on the screen"; exit 2 ;;
    *"-> 9"[0-9]" 1"[0-9][0-9]" 1"[0-9][0-9]*|*"-> 1"[01][0-9]" 1"[0-9][0-9]" 1"[0-9][0-9]*) bash $VMD/watch.sh $n-desk 150 > /dev/null; echo "$(date +%H:%M:%S) vm$VM $n: the desktop (shots/$n-desk.png)"; exit 0 ;;
  esac
done
echo "$(date +%H:%M:%S) vm$VM $n: no desktop after 90 minutes"; exit 1
