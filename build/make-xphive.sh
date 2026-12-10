#!/usr/bin/env bash
# The SYSTEM hive of NT 5.1 for the phase 1 card, as XP's base\ntsetup\hives makes SETUPREG.HIV
# (mkhives.cmd, mkhive1.cmd): setupreg.ini through the hive preprocessor (here RCPP, as
# tools/hive/make-hives.sh, with RESTRICT_CPU as mkhives sets it for the default hive) and
# loaded by REGINI -h into a new hive. It is the SYSTEM hive the kernel boots on in setup,
# with what NT 5's kernel reads that NT 4's hive lacks (Control\Arbiters, the PnP keys), and what
# text setup adds to it for the installed system (below).
#
# Usage:  build/make-xphive.sh       # -> obj/xp/hives/SYSTEM (and SYSTEM.REG, REGINI's log;
#                                    #    SYSTEM.DMP, setupreg.ini's hive dumped by HIVEDMP;
#                                    #    hivesys.reg, HIVESYS.INF as merged)
# Needs:  tools/make-tools.sh and tools/hive/make-hives.sh (RCPP, REGINI and HIVEDMP in obj/host)
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
for t in RCPP REGINI HIVEDMP; do
    [ -f "$W/RASPI/obj/host/$t.EXE" ] || { echo "make-xphive: no obj/host/$t.EXE (tools/make-tools.sh, tools/hive/make-hives.sh)"; exit 1; }
done

docker run --rm -e HUID="$(id -u):$(id -g)" -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro \
    -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
host() { bash /work/RASPI/tools/host.sh "$@"; }
export NTNLS="Z:\\work\\private\\windows\\winnls\\data"
H=/work/nt/base/ntsetup/hives
D=/work/RASPI/obj/xp/hives; rm -rf $D; mkdir -p $D; cd $D
host rcpp -R -P -I $H -f $H/setupreg.ini -DRESTRICT_CPU=4 -g SYSTEM.PP > /dev/null || { echo ">> rcpp setupreg.ini failed"; exit 1; }
rc=0; host regini -h SYSTEM System SYSTEM.PP > SYSTEM.OUT 2>&1 || rc=$?
tr -d "\r" < SYSTEM.OUT > SYSTEM.REG; rm -f SYSTEM.OUT
[ $rc = 0 ] || { echo ">> regini failed ($rc): obj/xp/hives/SYSTEM.REG"; tail -5 SYSTEM.REG; exit 1; }
host hivedmp -f SYSTEM | tr -d "\r" > SYSTEM.DMP 2>&1 || true
# (the hive of text setup, SETUPREG.HIV, is this hive as setupreg.ini makes it, before what text setup
# adds for the installed system, with build/xpsetupreg.reg merged by the host below)
cp SYSTEM SETUPREG.HIV
echo "   obj/xp/hives/SYSTEM: $(stat -c %s SYSTEM) bytes, $(grep -c "" SYSTEM.DMP) dump lines, $(grep -c "^REGINI:\|) : error:" SYSTEM.REG) REGINI errors"
# (the hive: for the host to finish, below)
chown -R $HUID $D
'

# then what text setup adds to it (spconfig.c): HIVESYS.INF of the CD ([DelReg], then [AddReg]:
# the services, the PnP and NLS keys, the Session Manager, ProductOptions) and what it writes
# besides: the code pages and language of intl.inf, the license data (build/xphive-setup.reg). HIVESYS.INF is data of the XP CD, in
# $XPINF (7z e "...Windows XP.ver.SP1.English.iso" I386/HIVESYS.INF on the NAS).
XPINF=${XPINF:-$W/../xpcd/inf}
[ -f "$XPINF/HIVESYS.INF" ] || { echo "make-xphive: no $XPINF/HIVESYS.INF (XPINF=, from the CD's I386)"; exit 1; }
D=$W/RASPI/obj/xp/hives
perl $W/RASPI/tools/inf2reg.pl "$XPINF/HIVESYS.INF" > $D/hivesys.reg
chmod u+w $D/SYSTEM
hivexregedit --merge --prefix "HKEY_LOCAL_MACHINE\\SYSTEM" $D/SYSTEM $D/hivesys.reg
hivexregedit --merge --prefix "HKEY_LOCAL_MACHINE\\SYSTEM" $D/SYSTEM $W/RASPI/build/xphive-setup.reg
hivexregedit --merge --prefix "HKEY_LOCAL_MACHINE\\SYSTEM" $D/SETUPREG.HIV $W/RASPI/build/xpsetupreg.reg
# (hivexregedit writes the subkey lists of a version 1.5 hive into these version 1.3 ones, which the kernel
# then splits wrongly when one is full: tools/hivelf.pl makes them the lists of the hive's own version)
perl $W/RASPI/tools/hivelf.pl $D/SYSTEM $D/SETUPREG.HIV
echo "   obj/xp/hives/SETUPREG.HIV, the hive of text setup, with xpsetupreg.reg: $(stat -c %s $D/SETUPREG.HIV) bytes"
echo "   obj/xp/hives/SYSTEM with HIVESYS.INF and xphive-setup.reg: $(stat -c %s $D/SYSTEM) bytes"
