#!/usr/bin/env bash
# What a new processor still lacks, measured against one that is done (docs/porting-guide.md): every file of the
# repository that names the reference processor and not the new one.
#   tools/archgap.sh NEW [-r REFERENCE] [-v] [PATH...]     (REFERENCE: arm64)
#   tools/archgap.sh riscv64                    counts by area
#   tools/archgap.sh riscv64 kernel boot        the files below kernel and boot
#   tools/archgap.sh riscv64 -v kernel/inc      and the lines that name the reference
# Two kinds: DIR, a directory or file of the reference's own (kernel/ke/arm64) without one of the new name, and
# CASE, a shared file with a case for the reference alone. A file looked at that needs nothing is written in
# docs/porting-none.tsv (platform TAB path TAB why) and is not listed again.
set -euo pipefail; export LC_ALL=C
cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/.."
ref=arm64 v= new= paths=()
while [ $# -gt 0 ]; do case $1 in -r) ref=$2; shift ;; -v) v=1 ;; -*) sed -n 2,11p "$0"; exit 2 ;; *) if [ -z "$new" ]; then new=$1; else paths+=("$1"); fi ;; esac; shift; done
[ -n "$new" ] || { sed -n 2,11p "$0"; exit 2; }
# (not the reference's own rigs, firmware and history; not what is vendored)
skip=(':!docs' ':!*.md' ':!clanker' ':!third_party' ':!arcfw' ':!tools/a64*' ':!tools/pi[0-9]*' ':!scripts/hardware' ':!scripts/debug' ':!tools/archgap.sh')
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
git grep --untracked -lIi "$ref" -- "${paths[@]:-.}" "${skip[@]}" | sort > "$T/ref" || true
git grep --untracked -lIi "$new" -- "${paths[@]:-.}" "${skip[@]}" | sort > "$T/new" || true
git ls-files -co --exclude-standard | sort > "$T/all"
awk -F'\t' -v p="$new" '$1 == p { print $2 }' docs/porting-none.tsv 2> /dev/null | sort > "$T/none"
while IFS= read -r f; do
    # (a file of the new one itself that only speaks of the reference)
    [[ ${f,,} != *"$new"* ]] || continue
    if [[ ${f,,} == *"$ref"* ]]; then
        # (a file of the machine: there when its directory, or a file of its name, has the new name)
        n=$(sed "s/$ref/$new/g" <<< "$f"); d=$(dirname "$n")
        if [ "$d" != "$(dirname "$f")" ]; then grep -qF -m1 "$d/" "$T/all" || echo "DIR  $(dirname "$f")"
        else grep -qxF "$n" "$T/all" || echo "DIR  $f"; fi
    else echo "CASE $f"; fi
done < <(comm -23 "$T/ref" "$T/new" | comm -23 - "$T/none") | sort -u > "$T/out"
if [ ${#paths[@]} -eq 0 ]; then
    awk '{ n = split($2, p, "/"); a = n > 2 ? p[1] "/" p[2] : p[1]; c[a, $1]++; k[a] = 1 } END { for (a in k) printf "%-28s %4d own  %4d shared\n", a, c[a, "DIR"], c[a, "CASE"] }' "$T/out" | sort
    echo "$(grep -c ^DIR "$T/out" || true) directories or files of $ref's own, $(grep -c ^CASE "$T/out" || true) shared files, without $new"
else
    while read -r k f; do echo "$k $f"; [ -z "$v" ] || [ "$k" != CASE ] || grep -niI "$ref" "$f" | cut -c1-150 | sed 's/^/       /'; done < "$T/out"
fi
