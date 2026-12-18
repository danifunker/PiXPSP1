#!/bin/bash
# ov.sh begin|end REL...: REL (a path of the XP tree, admin/pchealth/sr/kernel/filelist.c) made editable as
# ported/REL (from its .ntdiff, or a copy of the tree's file for a new overlay) / its .ntdiff written.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
R=$PIXP_REPO; N=$PIXP_SCRIPTS/build/nd.sh; X=$PIXP_BUILD/XPSP1; cd $R; op=$1; shift
for rel; do p=ported/$rel
  case $op in
  begin) if [ -f $p.ntdiff ]; then bash $N begin $p; elif [ -f $p ]; then :; else mkdir -p $(dirname $p); cp $X/$rel $p || { echo "no $X/$rel"; continue; }; chmod u+w $p; fi ;;
  end) if [ -f $p.ntdiff ]; then bash $N end $p; elif git ls-files --error-unmatch $p > /dev/null 2>&1; then :; else bash $N new $p nt/$rel > /dev/null; fi ;;
  esac
done
