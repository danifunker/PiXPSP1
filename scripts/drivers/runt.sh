#!/bin/bash
# runt.sh N WAIT: copy tN.cmd to the disk, boot, log on as Administrator, run it, wait, screenshot, stop, fetch tN.out
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
A=$PIXP_SCRIPTS/hardware/arm64; T=$PIXP_BUILD/tmp/a64krn; S=$PIXP_TMP; N=$1
sed 's/\r$//; s/$/\r/' $S/t$N.cmd > $S/t$N.crlf && mcopy -o -i $T/disk.img@@1M $S/t$N.crlf ::/t$N.cmd || exit 1
bash $A/qrun.sh start
for i in $(seq 1 90); do sleep 5; bash $A/qrun.sh shot $S/g1.png > /dev/null; cmp -s $S/g1.png $S/g13.png && break; done
echo "welcome after $i"
bash $A/qrun.sh key down sleep:1 ret
sleep 60
ls -la $T/snd.wav; d1=$(echo $N | cut -c1); d2=$(echo $N | cut -c2)
bash $A/qrun.sh key meta_l-r sleep:3 c shift-semicolon backslash t $d1 $d2 dot c m d sleep:1 ret
sleep ${2:-90}
bash $A/qrun.sh shot $S/t${N}a.png
ls -la $T/snd.wav
bash $A/qrun.sh stop; sleep 3
mcopy -n -o -i $T/disk.img@@1M ::/t$N.out $S/t$N.out && wc -l $S/t$N.out
