#!/bin/bash
# x86run.sh [SRC=::/DST ...]: the virt guest stopped, files copied to its disk, started; at the desktop the tracer
# exsx.py attached (exceptions of an X86* process: ex.out; its system calls: sx.out) and \x86t.exe run from the
# Run dialog; a screenshot (g3.png) and the logs summarized. PROG=name to type another program of the root.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
S=$PIXP_TMP; T=$PIXP_BUILD/tmp/a64txt; cd $PIXP_SCRIPTS/hardware/arm64
export MTOOLS_SKIP_CHECK=1; D="$T/disk.img@@1048576"
bash trun.sh stop > /dev/null; sleep 2
for a; do mcopy -o -i "$D" "${a%%=*}" "${a#*=}" || exit 1; done
mdel -i "$D" ::/x86ok.txt 2> /dev/null
bash trun.sh start > /dev/null; sleep ${BOOT:-210}; bash trun.sh key ctrl-esc sleep:3 esc sleep:2
perl -MIO::Socket::UNIX -e 'my $s = IO::Socket::UNIX->new(Peer => shift) or die; print $s "gdbserver tcp:127.0.0.1:12477\n"; sleep 1' $T/mon.sock > /dev/null
rm -f $S/ex.out $S/sx.out
(timeout -s INT ${RUN:-110} gdb-multiarch -q -batch -ex "set pagination off" -ex "set architecture aarch64" -ex "target remote 127.0.0.1:12477" -x $PIXP_SCRIPTS/debug/exsx.py > $S/ex.gdb.log 2>&1 &)
sleep 8; k=(meta_l-r sleep:6 backslash)
for c in $(echo "${PROG:-x86t.exe}" | sed "s/./& /g"); do [ "$c" = . ] && c=dot; k+=(sleep:2 "$c"); done
bash trun.sh key "${k[@]}" sleep:3 ret
sleep $((${RUN:-110} - 20)); bash trun.sh shot $S/g3.png > /dev/null
echo "exceptions:"; grep -v "^ x0=" $S/ex.out | cut -c1-230 | uniq -c | tail -${EXN:-12}
echo "system calls: $(grep -c "^\*" $S/sx.out)"; grep "^\*" $S/sx.out | awk '{print $3, $5, $7}' | uniq -c | tail -${SXN:-14}
