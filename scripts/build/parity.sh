#!/bin/bash
# parity.sh [OUT]: every image the 32-bit build has "ok" (BUILD-STATUS.txt of the repository) against the ARM64
# mirror: MISSING (no image of that base name) or UNRES (linked with names unresolved). Counts on stdout.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
R=$PIXP_REPO; O=$PIXP_BUILD/work64/RASPI/obj/xp/image; out=${1:-$PIXP_LOGS/parity.txt}
ls $O > /tmp/parity.$$.ls
awk '$1=="ok" && $2 !~ /\.lib$/ {print tolower($2), $3}' $R/BUILD-STATUS.txt | perl -e '
  open L, "<", shift; my (%base, %unres); while (<L>) { chomp; my $l = lc; if ($l =~ /^(.*)\.unresolved$/) { $unres{$1} = $_ } elsif ($l =~ /^(.*)\.(dll|exe|sys|cpl|ocx|ax|drv|scr|acm|tsp|com|ime|tlb|mst|d|dl)$/) { $base{$1} = 1 } }
  while (<STDIN>) { my ($img, $comp) = split; (my $b = $img) =~ s/\.[a-z0-9]+$//; next if $seen{$b}++;
    if (!$base{$b}) { print "MISSING $img $comp\n" } elsif ($unres{$b} && -s "'$O'/$unres{$b}") { print "UNRES $img $comp\n" } }' /tmp/parity.$$.ls | sort > $out
rm -f /tmp/parity.$$.ls
echo "$(grep -c "^MISSING" $out) missing, $(grep -c "^UNRES" $out) unresolved of $(awk '$1=="ok" && $2 !~ /\.lib$/' $R/BUILD-STATUS.txt | wc -l) images the 32-bit build has"
