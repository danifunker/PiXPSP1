#!/usr/bin/env bash
# Build the components of a scan (build/xpscan.sh NAME ...: obj/xp/scan/NAME/order.lst and edges.txt)
# once each, in the order the scan gives: a component after all it needs, those that need nothing
# of each other side by side (JOBS at a time). A component the scan marks "import library only" is
# built for that alone (IMPLIB=1). No component is built twice and none is retried: what fails is
# for the next scan and its fixes.
#
# Usage:  build/build-xporder.sh NAME [LOG]      LOG: pixp-build/xpcd/report/NAME-build.log, a line for each
#         JOBS=3  FROM=level  ONLY=regex
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
NAME=${1:?usage: build-xporder.sh NAME [LOG]}
S=../obj/xp/scan/$NAME
# (the scan is the work of the build image; the log and the levels are beside the other reports)
D=${REPORT:-$(cd ../../.. && pwd)/xpcd/report}; LOG=${2:-$D/$NAME-build.log}; LV=$D/$NAME-levels.txt
[ -f $S/order.lst ] || { echo "build-xporder: no $S/order.lst (build/xpscan.sh $NAME ...)"; exit 1; }
: > "$LOG"
# the level of each component: one more than the highest of what it needs
perl -e '
    my ($order, $edges) = @ARGV; my (%need, %mode, @c, %lv);
    open(my $f, "<", $order) or die; while (<$f>) { chomp; my ($c, $m) = split /\t/; push @c, $c; $mode{$c} = $m ? "import" : "whole" }
    open($f, "<", $edges) or die; while (<$f>) { chomp; my ($c, $d) = split /\t/; push @{$need{$c}}, $d }
    sub lv { my ($c, $depth) = @_; return $lv{$c} if defined $lv{$c}; return 0 if $depth > 200; $lv{$c} = 0; my $m = 0;
             for (@{$need{$c} || []}) { my $l = lv($_, $depth + 1) + 1; $m = $l if $l > $m } $lv{$c} = $m }
    print lv($_, 0), "\t$_\t$mode{$_}\n" for @c;' $S/order.lst $S/edges.txt | sort -n -s -k1,1 > $LV
one() {
    local c=$1 mode=$2 out x
    if [ "$mode" = import ]; then out=$(IMPLIB=1 bash make-xplib.sh "$c" 2>&1); else out=$(ALLOW_UNRESOLVED=1 bash make-xplib.sh "$c" 2>&1); fi
    if echo "$out" | grep -q "^   wrote obj/xp/image/"; then
        x=$(echo "$out" | grep -m1 "^   unresolved:" | wc -w); x=$(( x > 0 ? x - 1 : 0 ))
        echo "$c	IMAGE	$x unresolved, $(echo "$out" | grep -c "not built yet") libraries missing"
    elif echo "$out" | grep -q "^   wrote obj/xp/lib/\|^   made the targets of pass 0"; then
        echo "$c	$( [ "$mode" = import ] && echo IMPLIB || { echo "$out" | grep -q "LINK FAILED" && echo NOLINK || echo LIB; } )	$(echo "$out" | grep -m1 "LINK FAILED\|unresolved:" | cut -c1-160)"
    else
        x=$(echo "$out" | grep -m1 -E "CC FAIL|AS FAIL|RC FAIL|failed|TARGETTYPE|no lib|no source|error" | cut -c1-220)
        echo "$c	FAIL	${x:-$(echo "$out" | tail -1 | cut -c1-200)}"
    fi
}
export -f one
for l in $(cut -f1 $LV | sort -un); do
    [ "$l" -ge "${FROM:-0}" ] || continue
    awk -F"\t" -v l=$l '$1 == l { print $2 "\t" $3 }' $LV | grep -vE "${SKIP:-^(base|windows)/published(/|[[:space:]])|^public/}" | { [ -n "${ONLY:-}" ] && grep -E "$ONLY" || cat; } |
        # (DONE=log of an earlier run: the libraries and import libraries it made are not made again;
        # a library is whole whatever became of what its component links. The rest is.)
        { if [ -n "${DONE:-}" ]; then awk -F"\t" 'NR == FNR { if ($2 == "LIB" || $2 == "IMPLIB") ok[$1] = 1; next } !($1 in ok)' "$DONE" -; else cat; fi; } |
        xargs -P "${JOBS:-3}" -d "\n" -I{} bash -c 'IFS="	" read -r c m <<< "{}"; one "$c" "$m"' >> "$LOG"
    echo "level $l: $(cut -f2 "$LOG" | sort | uniq -c | tr -s " " | tr "\n" ",")"
done
