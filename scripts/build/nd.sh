#!/bin/bash
# nd.sh begin|end FILE...: FILE (repo path) made editable from its .ntdiff / its .ntdiff written back.
# nd.sh new FILE SOURCE...: make FILE.ntdiff over SOURCEs (relative to the ntroot) and ignore the plain file.
# nd.sh sync: update the .ntdiff of every plain file newer than it.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
R=$PIXP_REPO; N=$PIXP_NTROOT; cd $R; op=$1; shift
case $op in
begin) for f; do [ -f $f.ntdiff ] && { rm -f $f; perl tools/ntdiff.pl apply $N $f.ntdiff > /dev/null; chmod u+w $f; }; [ -f $f ] || echo "no $f"; done ;;
end) for f; do [ -f $f.ntdiff ] && perl tools/ntdiff.pl update $N $f.ntdiff; done ;;
new) f=$1; shift; perl tools/ntdiff.pl make $N $f "$@"; grep -qx "/$f" .gitignore || echo "/$f" >> .gitignore ;;
sync) git ls-files -co --exclude-standard '*.ntdiff' | while read d; do f=${d%.ntdiff}; [ -f $f ] && [ $f -nt $d ] && perl tools/ntdiff.pl update $N $d; done ;;
esac
