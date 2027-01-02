#!/usr/bin/env bash
# The components of a platform's build tree: build/xp-components.lst, every component of the XP tree (and of the
# trees that stand in for it) the port builds, one a line, in an order in which each can be built (the order
# they were first built in), and the commands that work on that list. The build itself is build/pixp.sh, whose
# "components" and "wine" stages are the commands of the same names here; the others are for work on the list.
#
#   build/pixp.sh -p PLATFORM tool COMMAND
#
# The platform is pixp.sh's to give (PIXP_PLATFORM): this script takes none and is not run by hand.
#
#   components      the whole list and the queues after it (build/xp-iis-queue.lst, build/xp-lang-queue.lst),
#                   twice: the second pass links what waited for an import library of the first. Before it the
#                   names of the lists are checked against the tree (a wrong one stops it); after it, that the
#                   files of the port still stand in the view and that nothing that built before fails now
#                   (build/xp-check.sh). Status 1: one of the checks found something
#   wine            the modules of Wine of third_party/wine/MODULES this tree has no image of (FORCE=1 builds
#                   every module)
#   list FILE       the components FILE names, one a line
#   stale           each component of the list whose sources of the port (ported/<component>) are newer than
#                   what it made
#   status          BUILD-STATUS.txt in the build tree: each component of the list, what it makes and whether
#                   that is there, whole or with names unresolved; then the files setup copies that nothing
#                   makes yet (SETUP-GAPS.txt of the last card), by component
#   gaps            try each component SETUP-GAPS.txt names that is not in the list; those that build are added
#                   to the list, the others logged with their error
#   unresolved      build the libraries the images with unresolved names wanted and nothing made (each
#                   component of them joins the list), then those images again
#   prime           the cache told what is built already, for a tree built before it existed
#   srcorder        build again the components whose image has C++ constructors of more than one of its own
#                   objects and was linked before the build kept the order of SOURCES (2026-11-26)
#   misc            build again the components whose MISCFILES in obj/xp/image are not their own
#                   (tools/xpmiscaudit.pl): a data file of XP left beside an image of the port
#
# Components whose inputs have not changed since their last good build are not built again (the cache of
# make-xplib.sh, obj/xp/cache; NOCACHE=1 builds them all), and a component that would write an image another
# component owns is refused (obj/xp/cache/owner).
#
# The log (one line a component and run) and the lists these commands make are in build-state of the build
# tree, not in obj: obj of the ARM64 tree belongs to the build container's user, and until 2026-12-25 the
# whole list could not be built there by this script at all (its log could not be opened).
# One at a time: CJ compilers each (default 2).
set -uo pipefail
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../scripts/common.sh"
REPO=$PIXP_REPO
P=${PIXP_PLATFORM:?build-xp: run it through build/pixp.sh, which gives the platform: build/pixp.sh -p PLATFORM tool COMMAND}
[ -f "$REPO/build/platforms/$P.conf" ] || { echo "build-xp: no platform '$P' (build/platforms)"; exit 2; }
. "$REPO/build/platforms/$P.conf"
W=$MIRROR
[ -d "$W/build" ] || { echo "build-xp: no build tree at $W"; exit 1; }
ST=$W/build-state; mkdir -p "$ST"
LIST=$REPO/build/xp-components.lst
LOG=$ST/build-xp.log
# (the log of the 32-bit tree was in obj/xp until 2026-12-25: its history is what "regress" compares with)
[ -f "$LOG" ] || [ ! -f "$W/obj/xp/build-xp.log" ] || cp "$W/obj/xp/build-xp.log" "$LOG"
export CJ=${CJ:-2}

# (the repository into the tree: scripts/common.sh; not again when build/pixp.sh has done it for this run)
sync_tree() { pixp_sync "$PIXP_ARCH"; }

# the list and the queues after it, as one list
ALL=$ST/all-components.lst
# (less what the platform leaves out, SKIP_COMPONENTS of its .conf, and with what it alone has,
# ALSO_COMPONENTS: the 32-bit HAL, built in the ARM64 tree as the list had it, failed there and left its
# import library, hal.lib, in place of the ARM64 HAL's, and the kernel no longer linked, 2026-12-26)
all_list() {
    { cat "$LIST" "$REPO/build/xp-iis-queue.lst" "$REPO/build/xp-lang-queue.lst" 2>/dev/null; printf '%s\n' ${ALSO_COMPONENTS:-}; } | grep . |
        awk -v skip=" $(echo ${SKIP_COMPONENTS:-} | tr A-Z a-z) " '!seen[tolower($0)]++ && index(skip, " " tolower($0) " ") == 0' > "$ALL"
}

# The components others take headers, message files and import libraries from: build/xp-first.lst, with those the
# platform adds (FIRST_COMPONENTS of its .conf). The component list has only some of them, in its alphabetical
# order, and a component starts with its obj directory emptied: in a new tree the makers of headers and the
# components that include them were built at the same moment, in the first round and, as each header published
# changes the key of every component, in the second again (riscv64, 2027-01-02: 57 of 68 failures, and two
# rounds of three hours each). Built before the list, and once more where something was not in the cache: some
# of them include the headers of others.
first_list() {
    { cat "$REPO/build/xp-first.lst"; printf '%s\n' ${FIRST_COMPONENTS:-}; } | grep . |
        awk -v skip=" $(echo ${SKIP_COMPONENTS:-} | tr A-Z a-z) " '!seen[tolower($0)]++ && index(skip, " " tolower($0) " ") == 0' > "$ST/first-components.lst"
}
build_first() {
    first_list; build_list "$ST/first-components.lst"
    # (the libraries a script makes, not a component: LIBRARY_SCRIPTS of the platform)
    for s in ${LIBRARY_SCRIPTS:-}; do (cd "$W/build" && PIXP_NTDIFF_SKIP=1 bash "$s") || echo ">> $s failed"; done
    # (counted, not "grep -q": that ends before the tail has written all, and with pipefail the round was left out)
    [ "$(tail -n "$(($(grep -c . "$ST/first-components.lst") + 1))" "$LOG" | grep "	" | grep -cv "(cached)")" -gt 0 ] || return 0
    build_list "$ST/first-components.lst"
}

# the components of FILE through build-xplist.sh, with a count
build_list() {
    local f=$1 n; n=$(grep -c . "$f")
    echo ">> $n components (log: $LOG)"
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
open(my $o, ">", "$w/BUILD-STATUS.txt") or die "build-xp: $w/BUILD-STATUS.txt: $!\n";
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
    perl "$REPO/tools/xpgapcomps.pl" "$W" "$LIST" > "$T" 2> "$ST/gaps.skipped"
    [ -s "$T" ] || { echo "   nothing to try"; rm -f "$T"; exit 0; }
    build_list "$T"
    tail -n "$(($(grep -c . "$T") + 1))" "$LOG" | awk -F"\t" '$2 == "OK" { print $1 }' >> "$LIST"
    rm -f "$T"; status ;;
unresolved)
    # the components of the list whose image still has unresolved names: build each (its log names the
    # libraries it wanted and nothing made, with their components), build those components, then each again
    sync_tree; status > /dev/null; T=$(mktemp); D=$(mktemp)
    awk '$1 == "unresolved" { print $4 }' "$W/BUILD-STATUS.txt" > "$T"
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
components)
    # (xp-check.sh: the lists by the names of the tree before anything is built; after the components, the files
    # of the port still in the view and what built before this run and fails in it)
    bash "$REPO/build/xp-check.sh" -t "$W" names || { echo ">> the component lists have names to correct: nothing built"; exit 1; }
    sync_tree; all_list; bash "$REPO/build/xp-check.sh" -t "$W" mark
    build_first; build_list "$ALL"; build_list "$ALL"
    r=0
    bash "$REPO/build/xp-check.sh" -t "$W" view || { echo ">> the view has lost files of the port: the images of this run are suspect"; r=1; }
    bash "$REPO/build/xp-check.sh" -t "$W" regress || { echo ">> components that built before this run fail in it (listed above)"; r=1; }
    exit $r ;;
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
        # (and built again when a file of the module, of a library compiled into it, of winecrt0, of the headers or the script is
        # newer than its image: until 2026-12-24 a module once built was never built again, and the 32-bit tree
        # had rsaenh, oleaut32, msxml3 and the script engines of November, without the changes made since)
        new=; [ -z "$img" ] || new=$(find third_party/wine/$mod $(for l in $libs; do echo third_party/wine/$l; done) third_party/wine/dlls/winecrt0 third_party/wine/include third_party/wine/gen/include build/make-winelib.sh -newer obj/xp/image/$img -type f 2>/dev/null | head -1)
        [ "${FORCE:-0}" = 1 ] || [ -n "$new" ] || [ -z "$(ls obj/xp/image 2>/dev/null | grep -ix "$name.wine-files")" ] || [ -z "$img" ] || continue
        (cd build && bash make-winelib.sh $mod $libs) > $WL/$name.log 2>&1
        r=$(grep -E "wrote obj/xp/image|CC FAIL|LINK FAILED|unresolved:" $WL/$name.log | tail -2 | tr "\n" " " | cut -c1-200)
        echo "   $mod: ${r:-$(tail -1 $WL/$name.log | cut -c1-160)}"
        grep -q "wrote obj/xp/image" $WL/$name.log || f=$((f + 1))
    done < "$REPO/third_party/wine/MODULES"
    [ $f = 0 ] || { echo ">> $f modules of Wine did not build ($WL)"; exit 1; } ;;
prime)
    # build/build-xp.sh prime: the cache told what the tree holds already (make-xplib.sh, PRIME=1): nothing is built
    sync_tree; all_list; p=0; n=0
    # (twice: the stamp of a component names the libraries it links by the keys their components get in the first pass)
    # (ALLOW_UNRESOLVED=1, as build-xplist.sh builds: it is a part of the key, and until 2026-12-25 the stamps
    # made here were of another key than the list's builds asked for: a primed tree was built again whole)
    for pass in 1 2; do p=0; n=0
    while read -r c; do [ -n "$c" ] || continue; n=$((n + 1)); (cd "$W/build" && PRIME=1 ALLOW_UNRESOLVED=1 bash make-xplib.sh "$c") > /tmp/prime.$$ 2>&1 && p=$((p + 1)) || { [ $pass = 1 ] || cat /tmp/prime.$$; }; done < "$ALL"
    done
    rm -f /tmp/prime.$$; echo ">> $p of $n components are in the cache; the others are built at the next build" ;;
srcorder)
    # build/build-xp.sh srcorder: the images whose C++ constructors come from more than one of their own objects
    # (the map of each: its "$initializer$" symbols of objs:), by the component that makes each (obj/xp/cache/owner),
    # where that component has not been built since make-xplib.sh links in the order of SOURCES (no mark in
    # obj/xp/cache/srcorder). Built whatever the cache says (each build is recorded in it).
    sync_tree; all_list; T=$ST/srcorder.lst
    perl "$REPO/tools/xpsrcorder.pl" "$W/obj/xp/image" "$W/obj/xp/cache/owner" "$W/BUILD-STATUS.txt" "$W/obj/xp/cache/srcorder" > "$T"
    # (in the order of the list)
    grep -ixFf "$T" "$ALL" > "$T.new"; grep -vixFf "$ALL" "$T" >> "$T.new"; mv "$T.new" "$T"
    if [ -s "$T" ]; then NOCACHE=1 build_list "$T"; else echo ">> every such image is linked in the order of SOURCES already"; fi ;;
misc)
    # build/build-xp.sh misc: the components one of whose MISCFILES is in obj/xp/image as another file than theirs
    # (tools/xpmiscaudit.pl), built again with TAKE=1, which places the file and makes it theirs.
    sync_tree; all_list; T=$ST/misc.lst
    perl "$REPO/tools/xpmiscaudit.pl" "$ALL" "$W/obj/xp/image" "$W/ported" "$W/../XPSP1" | cut -d" " -f1 | sort -u > "$T"
    if [ -s "$T" ]; then TAKE=1 NOCACHE=1 build_list "$T"; else echo ">> every MISCFILES file in obj/xp/image is the one of its component"; fi ;;
*) sed -n '2,37p' "$0"; exit 1 ;;
esac
