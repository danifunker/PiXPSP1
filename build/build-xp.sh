#!/usr/bin/env bash
# The XP part of the build as one command over one list: build/xp-components.lst, every component of the XP
# tree (and of the trees that stand in for it) the port builds, one a line, in an order in which each can be
# built (the order they were first built in). Until 2026-11-25 components were built one at a time by hand
# as they were fixed, and nothing said which they were: an image linked before a fix of the build stayed as
# it was (mapistub.dll and netui2.dll without exports), and a file setup wanted and nobody had built was
# found when a program did not start (msftedit.dll, WordPad).
#
#   build/build-xp.sh status          BUILD-STATUS.txt: each component of the list, what it makes and whether
#                                     that is there, whole or with names unresolved; then the files setup
#                                     copies that nothing makes yet (SETUP-GAPS.txt), by component
#   build/build-xp.sh stale           build again each component of the list whose sources of the port
#                                     (ported/<component>) are newer than what it made
#   build/build-xp.sh list FILE       build the components FILE names, one a line (log: obj/xp/build-xp.log)
#   build/build-xp.sh gaps            try each component SETUP-GAPS.txt names that is not in the list; those
#                                     that build are added to the list, the others logged with their error
#   build/build-xp.sh unresolved      build the libraries the images with unresolved names wanted and nothing
#                                     made (each component of them joins the list), then those images again
#   build/build-xp.sh all             the whole list, twice (the second pass links what waited for an import
#                                     library of the first), then "card"
#   build/build-xp.sh card            what follows the components: both kernels, the signatures of the
#                                     Terminal Services stack, the setup INFs, the data of the CD, the card
#
# Run in the build tree (pixp-build/work/RASPI, a copy of this repository: "sync" below copies the tracked
# and new files there, as scratch/bsum.sh did). One at a time: CJ compilers each (default 2).
set -uo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
W=${PIXP_TREE:-/run/media/dani/BigDisk/pixp-build/work/RASPI}
LIST=$REPO/build/xp-components.lst
LOG=$W/obj/xp/build-xp.log
export CJ=${CJ:-2}

sync_tree() {
    [ "$REPO" = "$W" ] && return 0
    # (SETUP-GAPS.txt and BUILD-STATUS.txt are made in the build tree and copied here, never the other way:
    # until 2026-11-25 this copy put the list of a week before back over the one the card build had made)
    (cd "$REPO" && git ls-files -co --exclude-standard | grep -vx "SETUP-GAPS.txt\|BUILD-STATUS.txt" | rsync -a --files-from=- . "$W/")
}

# the components of FILE through build-xplist.sh, with a count
build_list() {
    local f=$1 n; n=$(grep -c . "$f")
    echo ">> $n components (log: ${LOG#$W/})"
    (cd "$W/build" && bash build-xplist.sh "$f" "$LOG")
    tail -n "$((n + 1))" "$LOG" | awk -F"\t" '{ s[$2]++ } END { for (k in s) printf "   %s: %d\n", k, s[k] }'
}

status() {
    perl - "$LIST" "$W" "$REPO" <<'EOF'
use strict; use warnings;
my ($list, $w, $repo) = @ARGV;
my (%t, @c, %in);
open(my $h, "<", "$w/obj/xp/scan/targets.txt") or die "build-xp: no obj/xp/scan/targets.txt (build/xpscan.sh)\n";
while (<$h>) { chomp; my ($c, @f) = split /\t/; my %f = map { /^(\w+)=(.*)/ ? ($1, $2) : () } @f; $t{lc $c} = \%f }
open($h, "<", $list) or die "build-xp: $list: $!\n";
while (<$h>) { chomp; next unless length; push @c, $_; $in{lc $_} = 1 }
my %ext = (DYNLINK => "dll", PROGRAM => "exe", PROGLIB => "exe", DRIVER => "sys", EXPORT_DRIVER => "sys", MINIPORT => "sys", GDI_DRIVER => "dll", HAL => "dll");
my (%n, @rows);
for my $c (@c) {
    my $f = $t{lc $c} || {}; my $type = $f->{TARGETTYPE} // "?"; my $name = $f->{TARGETNAME} // "?";
    my $state;
    if (my $e = $ext{$type}) {
        $e = $f->{TARGETEXT} if $f->{TARGETEXT} && $f->{TARGETEXT} !~ /^lib$/i;
        my ($img) = grep { -s } map { "$w/obj/xp/image/$_.$e" } $name, lc $name;
        ($img) = grep { -s } glob("$w/obj/xp/image/" . join("", map { /[a-z]/i ? "[" . lc($_) . uc($_) . "]" : $_ } split //, $name) . ".*") unless $img;
        my $u = "$w/obj/xp/image/$name.unresolved"; my $un = -s $u ? do { open(my $x, "<", $u); my %s; $s{$_}++ while <$x>; scalar keys %s } : 0;
        $state = !$img ? "NO IMAGE" : $un ? "unresolved $un" : "ok";
        $name .= ".$e";
    } else {
        $state = (glob("$w/obj/xp/lib/$c/*.lib"))[0] ? "ok" : "NO LIBRARY"; $name .= ".lib";
    }
    $n{$state =~ /^unresolved/ ? "unresolved" : $state}++;
    push @rows, sprintf("%-12s %-22s %s", $state, $name, $c);
}
my (%gap, $files, $nocomp);
if (open($h, "<", "$w/SETUP-GAPS.txt")) { while (<$h>) { next if /^#/; my ($f, @cs) = split; next unless defined $f; $files++; $nocomp++ unless @cs } }
# (the components to try, chosen as "gaps" chooses them)
for (`perl "$repo/tools/xpgapcomps.pl" "$w" "$list" -v 2>/dev/null`) { chomp; my ($c, $f) = split /\t/; push @{ $gap{$c} }, $f }
my @todo = sort keys %gap;
open(my $o, ">", "$repo/BUILD-STATUS.txt") or die;
print $o "# Made by build/build-xp.sh status: the components of build/xp-components.lst and what each has made in the\n# build tree, then what setup copies and nothing makes yet. Not kept by hand.\n#\n";
printf $o "# %d components: %s\n", scalar @c, join(", ", map { "$n{$_} $_" } sort keys %n);
printf $o "# %d files setup copies are not made (SETUP-GAPS.txt): %d components not in the list would make %d of them,\n#   %d files have no component in any tree\n\n", $files // 0, scalar @todo, do { my $s = 0; $s += scalar @{ $gap{$_} } for @todo; $s }, $nocomp // 0;
print $o "$_\n" for sort { ($a =~ /^ok/) <=> ($b =~ /^ok/) || $a cmp $b } @rows;
print $o "\n# Not in the list (build/build-xp.sh gaps tries them):\n";
printf $o "%-52s %s\n", $_, join(" ", @{ $gap{$_} }) for @todo;
close $o;
printf "   BUILD-STATUS.txt: %d components (%s); %d components to try for %d missing files\n", scalar @c, join(", ", map { "$n{$_} $_" } sort keys %n), scalar @todo, $files // 0;
EOF
}

case ${1:-} in
status) status ;;
stale)
    sync_tree; T=$(mktemp)
    while read -r c; do
        [ -n "$c" ] && [ -d "$W/ported/$c" ] || continue
        o=$(ls -t "$W/obj/xp/lib/$c"/*.lib 2>/dev/null | head -1)
        if [ -z "$o" ] || [ -n "$(find "$W/ported/$c" -maxdepth 1 -type f -newer "$o" -print -quit)" ]; then echo "$c"; fi
    done < "$LIST" > "$T"
    if [ -s "$T" ]; then build_list "$T"; else echo "   nothing of ported/ is newer than what it made"; fi
    rm -f "$T" ;;
list) sync_tree; build_list "${2:?build-xp.sh list FILE}" ;;
gaps)
    sync_tree; T=$(mktemp)
    # (which component for a file, and which never: tools/xpgapcomps.pl)
    perl "$REPO/tools/xpgapcomps.pl" "$W" "$LIST" > "$T" 2> "$W/obj/xp/build-xp-gaps.skipped"
    [ -s "$T" ] || { echo "   nothing to try"; rm -f "$T"; exit 0; }
    build_list "$T"
    tail -n "$(($(grep -c . "$T") + 1))" "$LOG" | awk -F"\t" '$2 == "OK" { print $1 }' >> "$LIST"
    rm -f "$T"; status ;;
unresolved)
    # the components of the list whose image still has unresolved names: build each (its log names the
    # libraries it wanted and nothing made, with their components), build those components, then each again
    sync_tree; status > /dev/null; T=$(mktemp); D=$(mktemp)
    awk '$1 == "unresolved" { print $4 }' "$REPO/BUILD-STATUS.txt" > "$T"
    [ -s "$T" ] || { echo "   no image of the list has unresolved names"; rm -f "$T" "$D"; exit 0; }
    for round in 1 2 3; do
        : > "$LOG.deps"; build_list "$T"
        cut -f2 "$LOG.deps" | sort -u | grep -vxiFf "$LIST" > "$D"
        [ -s "$D" ] || break
        echo ">> round $round: $(grep -c . "$D") components of libraries they want"
        build_list "$D"
        tail -n "$(($(grep -c . "$D") + 1))" "$LOG" | awk -F"\t" '$2 == "OK" { print $1 }' >> "$LIST"
        tail -n "$(($(grep -c . "$D") + 1))" "$LOG" | grep -q "	OK	" || break
    done
    rm -f "$T" "$D"; status ;;
all) sync_tree; build_list "$LIST"; build_list "$LIST"; "$0" card; status ;;
card)
    sync_tree; cd "$W" || exit 1
    # (the list of protected files, of what the last card had: built again when it changes)
    if [ -f obj/xp/card-files.txt ]; then
        X=../../XPSP1/base/subsys/sm/sfc/files/usa; P=ported/base/subsys/sm/sfc/files/usa; ch=0
        for h in wks per; do
            perl tools/xpsfclist.pl $X/x86_$h.h obj/xp/card-files.txt > /tmp/arm_$h.h.$$ 2>/dev/null
            cmp -s /tmp/arm_$h.h.$$ $P/arm_$h.h || { cp /tmp/arm_$h.h.$$ $P/arm_$h.h; cp $P/arm_$h.h "$REPO/$P/arm_$h.h"; ch=1; }
            rm -f /tmp/arm_$h.h.$$
        done
        [ $ch = 0 ] || { echo ">> the list of protected files changed: sfcfiles.dll"; (cd build && bash make-xplib.sh base/subsys/sm/sfc/files/usa | tail -1); }
    fi
    for s in "make-xpkernel.sh mp" "make-xpkernel.sh up" make-xptscert.sh make-xptxtsetup.sh make-xpcddata.sh make-xpsetupcard.sh; do
        echo ">> build/$s"; bash build/$s > obj/xp/build-xp-step.log 2>&1 || { tail -5 obj/xp/build-xp-step.log; echo ">> build/$s FAILED"; exit 1; }
        tail -1 obj/xp/build-xp-step.log
    done
    cp SETUP-GAPS.txt "$REPO/SETUP-GAPS.txt" ;;
*) sed -n '2,26p' "$0"; exit 1 ;;
esac
