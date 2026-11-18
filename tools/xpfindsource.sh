#!/usr/bin/env bash
# Where the source trees mention the files the port lacks: for each name of NAMES (one file on a
# line: vbscript.dll), the directories of each tree whose build files name it: sources and
# makefiles, export definitions (LIBRARY name), version resources (OriginalFilename), dirs files.
# A directory that names the file in its own sources or .def is most likely the one that builds it.
#
# Usage:  tools/xpfindsource.sh NAMES OUT TREE=LABEL...
#         -> OUT/found-LABEL.txt: "file<TAB>hits<TAB>directory" lines, the directories with most hits first
set -uo pipefail
NAMES=${1:?usage: xpfindsource.sh NAMES OUT TREE=LABEL...}; OUT=${2:?}; shift 2
mkdir -p "$OUT"
# the names and, for a module, its base name as a .def and a sources file have it
tr A-Z a-z < "$NAMES" | sed 's/\r$//' | grep . | sort -u > "$OUT/names.txt"
for t; do
    tree=${t%%=*}; label=${t##*=}
    [ -d "$tree" ] || { echo "no $tree"; continue; }
    ( cd "$tree" &&
      grep -rIiowF -f "$OUT/names.txt" \
          --include=sources --include='sources.*' --include='*.inc' --include='makefile*' --include='*.mk' \
          --include='*.def' --include='*.src' --include='*.rc' --include='*.rcv' --include='*.rc2' --include=dirs \
          --include='*.inf' --include='*.inx' --include='*.ddf' . 2>/dev/null ) |
    awk -F: '{ f = $1; m = tolower($NF); sub(/^\.\//, "", f); d = f; sub(/\/[^\/]*$/, "", d);
               w = (f ~ /(sources[^\/]*|\.def|\.src|makefile[^\/]*)$/) ? 5 : 1;     # its own build files count more
               hit[m "\t" d] += w }
         END { for (k in hit) print hit[k] "\t" k }' |
    sort -t$'\t' -k2,2 -k1,1nr |
    awk -F'\t' '{ if ($2 != last) { n = 0; last = $2 } if (++n <= 3) print $2 "\t" $1 "\t" $3 }' > "$OUT/found-$label.txt"
    echo "$label: $(cut -f1 "$OUT/found-$label.txt" | sort -u | wc -l) of $(wc -l < "$OUT/names.txt") names mentioned"
done
