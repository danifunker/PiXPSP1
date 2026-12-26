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
#   build/build-xp.sh wine            the modules of Wine of third_party/wine/MODULES this tree has no image of
#   build/build-xp.sh card            what follows the components: both kernels, the signatures of the
#                                     Terminal Services stack, the setup INFs, the data of the CD, the card
#                                     then the card against the last good one (compare); regressions stop it
#   build/build-xp.sh prime           the cache told what is built already, for a tree built before it existed
#   build/build-xp.sh srcorder        build again the components whose image has C++ constructors of more than
#                                     one of its own objects and was linked before the build kept the order of
#                                     SOURCES (2026-11-26). Does nothing once all are done
#   build/build-xp.sh misc            build again the components whose MISCFILES in obj/xp/image are not their own
#                                     (tools/xpmiscaudit.pl): a data file of XP left beside an image of the port
#   build/build-xp.sh compare [OLD [NEW]]   a card against the last good one, pixp-build/xp-setup-sd.good.img.xz:
#                                     files gone, images shrunk or without exports they had (tools/xpcardcmp.pl)
#
# "all", "prime" and "srcorder" take the list and the queues that follow it, build/xp-iis-queue.lst (IIS) and
# build/xp-lang-queue.lst (the languages): obj/xp/all-components.lst.
#
# Components whose inputs have not changed since their last good build are not built again (the cache of
# make-xplib.sh, obj/xp/cache; NOCACHE=1 builds them all), and a component that would write an image another
# component owns is refused (obj/xp/cache/owner).
#
# Run in the build tree (pixp-build/work/RASPI, a copy of this repository: "sync" below copies the tracked
# and new files there, as scratch/bsum.sh did). One at a time: CJ compilers each (default 2).
set -uo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
# (where this machine builds: PIXP_BUILD of build/local.conf, see build/local.conf.example and build/set-trees.sh;
# PIXP_TREE names the build tree itself, for a second one)
[ -f "$HERE/local.conf" ] && . "$HERE/local.conf"
W=${PIXP_TREE:-${PIXP_BUILD:-/run/media/dani/BigDisk/pixp-build}/work/RASPI}
LIST=$REPO/build/xp-components.lst
LOG=$W/obj/xp/build-xp.log
export CJ=${CJ:-2}

sync_tree() {
    [ "$REPO" = "$W" ] && { gen_parser "$W"; return 0; }
    # (SETUP-GAPS.txt and BUILD-STATUS.txt are made in the build tree and copied here, never the other way:
    # until 2026-11-25 this copy put the list of a week before back over the one the card build had made)
    (cd "$REPO" && git ls-files -co --exclude-standard | grep -vx "SETUP-GAPS.txt\|BUILD-STATUS.txt" | rsync -a --files-from=- . "$W/")
    gen_parser "$W"
}
# (the parser of DirectUI is generated on the host into obj/xp/gen; a tree whose obj was moved or cleared lost it
# and the component then failed with "sources missing" while its old library went on being linked)
gen_parser() {
    [ -f "$1/obj/xp/gen/windows/advcore/duser/directui/engine/parser/parse.cpp" ] || (cd "$1/build" && bash make-xpduiparser.sh)
}

# The card just built against the last good one, pixp-build/xp-setup-sd.good.img.xz (a link to the card of the
# last installation that was seen through; moved by hand when a new card has been installed and checked):
# files that went, images that shrank or lost exports (tools/xpcardcmp.pl). Status 1: regressions.
compare_card() {
    local old=${1:-$W/../../xp-setup-sd.good.img.xz} new=${2:-$W/obj/xp/xp-setup-sd.img} v=${3:-}
    [ -e "$old" ] || { echo ">> no card to compare with ($old)"; return 0; }
    echo ">> the card against $(basename "$(readlink -f "$old")")"
    TMPDIR=$W/obj/xp perl "$REPO/tools/xpcardcmp.pl" "$old" "$new" $v > "$W/obj/xp/card-compare.txt" 2>&1; local st=$?
    if [ -n "$v" ]; then cat "$W/obj/xp/card-compare.txt"; else grep -v "^    " "$W/obj/xp/card-compare.txt"; grep -A12 "^GONE\|^SHRUNK\|^EXPORTS\|^IMPORTS\|^MACHINE" "$W/obj/xp/card-compare.txt" | grep "^    " | head -40; echo "   (all of it: obj/xp/card-compare.txt)"; fi
    return $st
}

# the list and the queues after it, as one list
ALL=$W/obj/xp/all-components.lst
all_list() { mkdir -p "$W/obj/xp"; cat "$LIST" "$REPO/build/xp-iis-queue.lst" "$REPO/build/xp-lang-queue.lst" 2>/dev/null | grep . | awk '!seen[tolower($0)]++' > "$ALL"; }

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
        : > "$LOG.deps"; NOCACHE=1 build_list "$T"   # (linked again whatever the cache says: a library a sources file does not name may have come)
        cut -f2 "$LOG.deps" | sort -u | grep -vxiFf "$LIST" > "$D"
        [ -s "$D" ] || break
        echo ">> round $round: $(grep -c . "$D") components of libraries they want"
        build_list "$D"
        tail -n "$(($(grep -c . "$D") + 1))" "$LOG" | awk -F"\t" '$2 == "OK" { print $1 }' >> "$LIST"
        tail -n "$(($(grep -c . "$D") + 1))" "$LOG" | grep -q "	OK	" || break
    done
    rm -f "$T" "$D"; status ;;
all)
    # (xp-check.sh: the lists by the names of the tree before anything is built; after the components, the files
    # of the port still in the view and what built before this run and fails in it)
    bash "$REPO/build/xp-check.sh" -t "$W" names || { echo ">> the component lists have names to correct: nothing built"; exit 1; }
    sync_tree; all_list; bash "$REPO/build/xp-check.sh" -t "$W" mark
    build_list "$ALL"; build_list "$ALL"
    bash "$REPO/build/xp-check.sh" -t "$W" view || echo ">> the view has lost files of the port: the images of this run are suspect"
    bash "$REPO/build/xp-check.sh" -t "$W" regress || echo ">> components that built before this run fail in it (listed above)"
    "$0" card; status ;;
wine)
    # build/build-xp.sh wine: the modules of Wine the port has (third_party/wine/MODULES, each with the libraries of
    # Wine compiled into it) that this tree has no image of yet (FORCE=1: all of them), from the files the
    # repository carries or, for a module not vendored, the whole tree of Wine beside the build directory.
    # Until 2026-12-24 nothing built this list: each module was built by hand in the mirror it was wanted in, and
    # the 32-bit port lacked the thirteen the ARM64 port had got since (the Script Host among them).
    # (the logs outside obj/xp, which belongs to the build container in the ARM64 tree: the first run there could
    # write none and counted every module as failed, 2026-12-24)
    WL=${PIXP_LOGS:-$(dirname "$(dirname "$W")")/logs}/wine/$(basename "$(dirname "$W")"); mkdir -p "$WL"
    sync_tree; cd "$W" || exit 1; f=0
    while read -r mod libs; do
        case $mod in ""|"#"*) continue ;; esac
        name=$(basename $mod); name=${name%.ocx}
        # (built: its image and the list of the files it was built of; a failed build leaves the list alone)
        img=$(ls obj/xp/image 2>/dev/null | grep -ix "$name\.\(dll\|exe\|ocx\|drv\)" | head -1)
        # (and built again when a file of the module, of a library compiled into it, of winecrt0 or the script is
        # newer than its image: until 2026-12-24 a module once built was never built again, and the 32-bit tree
        # had rsaenh, oleaut32, msxml3 and the script engines of November, without the changes made since)
        new=; [ -z "$img" ] || new=$(find third_party/wine/$mod $(for l in $libs; do echo third_party/wine/$l; done) third_party/wine/dlls/winecrt0 build/make-winelib.sh -newer obj/xp/image/$img -type f 2>/dev/null | head -1)
        [ "${FORCE:-0}" = 1 ] || [ -n "$new" ] || [ -z "$(ls obj/xp/image 2>/dev/null | grep -ix "$name.wine-files")" ] || [ -z "$img" ] || continue
        (cd build && bash make-winelib.sh $mod $libs) > $WL/$name.log 2>&1
        r=$(grep -E "wrote obj/xp/image|CC FAIL|LINK FAILED|unresolved:" $WL/$name.log | tail -2 | tr "\n" " " | cut -c1-200)
        echo "   $mod: ${r:-$(tail -1 $WL/$name.log | cut -c1-160)}"
        grep -q "wrote obj/xp/image" $WL/$name.log || f=$((f + 1))
    done < "$REPO/third_party/wine/MODULES"
    [ $f = 0 ] || { echo ">> $f modules of Wine did not build ($WL)"; exit 1; } ;;
card)
    sync_tree; cd "$W" || exit 1
    # (the list of protected files, of what the last card had: built again when it changes)
    if [ -f obj/xp/card-files.txt ]; then
        X=../../XPSP1/base/subsys/sm/sfc/files/usa; P=ported/base/subsys/sm/sfc/files/usa; ch=0
        for h in wks per; do
            perl tools/xpsfclist.pl $X/x86_$h.h obj/xp/card-files.txt > /tmp/arm_$h.h.$$ 2>/dev/null
            cmp -s /tmp/arm_$h.h.$$ $P/arm_$h.h || { cp /tmp/arm_$h.h.$$ $P/arm_$h.h; cp $P/arm_$h.h "$REPO/$P/arm_$h.h"; ch=1; }
            # (ARM64: the same with the native Agent in %SystemRoot%\msagent64, as XP's 64-bit list has it; the x86
            # Agent of msagent is not protected. build/make-xptxtsetup.sh)
            sed 's/%systemroot%\\\\msagent\\\\/%systemroot%\\\\msagent64\\\\/' $P/arm_$h.h > /tmp/arm64_$h.h.$$
            cmp -s /tmp/arm64_$h.h.$$ "$REPO/$P/arm64_$h.h" || { cp /tmp/arm64_$h.h.$$ $P/arm64_$h.h; cp $P/arm64_$h.h "$REPO/$P/arm64_$h.h"; }
            rm -f /tmp/arm64_$h.h.$$
            rm -f /tmp/arm_$h.h.$$
        done
        [ $ch = 0 ] || { echo ">> the list of protected files changed: sfcfiles.dll"; (cd build && bash make-xplib.sh base/subsys/sm/sfc/files/usa | tail -1); }
    fi
    for s in "make-xpkernel.sh mp" "make-xpkernel.sh up" "make-mzimeja.sh ime imepad" make-xptscert.sh make-xptxtsetup.sh make-xpcddata.sh; do
        echo ">> build/$s"; bash build/$s > obj/xp/build-xp-step.log 2>&1 || { tail -5 obj/xp/build-xp-step.log; echo ">> build/$s FAILED"; exit 1; }
        tail -1 obj/xp/build-xp-step.log
    done
    # (the card: the one card script, of the repository)
    echo ">> build/make-card.sh"; bash "$REPO/build/make-card.sh" --platform arm --no-verify > obj/xp/build-xp-step.log 2>&1 || { tail -5 obj/xp/build-xp-step.log; echo ">> build/make-card.sh FAILED"; exit 1; }
    tail -1 obj/xp/build-xp-step.log
    # (what the card build left off for unresolved names: until 2026-11-26 only the last line of its log was shown,
    # and a card without shell32.dll and advapi32.dll was "written" like any other)
    n=$(grep -c "not on the card (unresolved names)" obj/xp/build-xp-step.log)
    [ "$n" = 0 ] || { echo ">> $n files left off the card, their images have unresolved names:"; sed -n "s/^   not on the card (unresolved names): //p" obj/xp/build-xp-step.log | tr "\n" " " | fold -s -w 150; echo; }
    cp SETUP-GAPS.txt "$REPO/SETUP-GAPS.txt"
    compare_card || { echo ">> the card has regressions against the last good one: not for an installation (CARD_REGRESSIONS_OK=1 passes this)"; [ "${CARD_REGRESSIONS_OK:-0}" = 1 ] || exit 1; } ;;
prime)
    # build/build-xp.sh prime: the cache told what the tree holds already (make-xplib.sh, PRIME=1): nothing is built
    sync_tree; all_list; p=0; n=0
    # (twice: the stamp of a component names the libraries it links by the keys their components get in the first pass)
    for pass in 1 2; do p=0; n=0
    while read -r c; do [ -n "$c" ] || continue; n=$((n + 1)); (cd "$W/build" && PRIME=1 bash make-xplib.sh "$c") > /tmp/prime.$$ 2>&1 && p=$((p + 1)) || { [ $pass = 1 ] || cat /tmp/prime.$$; }; done < "$ALL"
    done
    rm -f /tmp/prime.$$; echo ">> $p of $n components are in the cache; the others are built at the next build" ;;
srcorder)
    # build/build-xp.sh srcorder: the images whose C++ constructors come from more than one of their own objects
    # (the map of each: its "$initializer$" symbols of objs:), by the component that makes each (obj/xp/cache/owner),
    # where that component has not been built since make-xplib.sh links in the order of SOURCES (no mark in
    # obj/xp/cache/srcorder). Built whatever the cache says (each build is recorded in it).
    sync_tree; all_list; T=$W/obj/xp/srcorder.lst
    perl "$REPO/tools/xpsrcorder.pl" "$W/obj/xp/image" "$W/obj/xp/cache/owner" "$W/BUILD-STATUS.txt" "$W/obj/xp/cache/srcorder" > "$T"
    # (in the order of the list)
    grep -ixFf "$T" "$ALL" > "$T.new"; grep -vixFf "$ALL" "$T" >> "$T.new"; mv "$T.new" "$T"
    if [ -s "$T" ]; then NOCACHE=1 build_list "$T"; else echo ">> every such image is linked in the order of SOURCES already"; fi ;;
misc)
    # build/build-xp.sh misc: the components one of whose MISCFILES is in obj/xp/image as another file than theirs
    # (tools/xpmiscaudit.pl), built again with TAKE=1, which places the file and makes it theirs.
    sync_tree; all_list; T=$W/obj/xp/misc.lst
    perl "$REPO/tools/xpmiscaudit.pl" "$ALL" "$W/obj/xp/image" "$W/ported" "$W/../XPSP1" | cut -d" " -f1 | sort -u > "$T"
    if [ -s "$T" ]; then TAKE=1 NOCACHE=1 build_list "$T"; else echo ">> every MISCFILES file in obj/xp/image is the one of its component"; fi ;;
compare)
    # build/build-xp.sh compare [OLD [NEW]]: a card against the last good one (tools/xpcardcmp.pl)
    compare_card "${2:-}" "${3:-}" -v ;;
*) sed -n '2,42p' "$0"; exit 1 ;;
esac
