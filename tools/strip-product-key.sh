#!/usr/bin/env bash
# strip-product-key.sh: take the Windows product key out of a PiXP setup card image, so the image can be
# given to someone else. The answer file stays on the card, with a line that shows where a key goes, and a
# note at the top of the card (PRODUCT-KEY.TXT) tells whoever gets the card what to do.
#
# Usage:  tools/strip-product-key.sh IMAGE            change IMAGE itself
#         tools/strip-product-key.sh IMAGE OUT        copy IMAGE to OUT first, change the copy
#
# IMAGE is a raw card image (.img), of either port. A VMware or QEMU disk (.vmdk, .qcow2) is not changed
# here: strip the raw image, then make the disk from it again.
#
# What it does, with Rusty Backup's rb-cli (https://github.com/danifunker/rusty-backup):
#   1. finds the answer file of the setup source (\arm\winnt.sif or \arm64\winnt.sif) on the first partition;
#   2. rewrites its ProductKey line as a comment with a placeholder (rb-cli edit);
#   3. puts PRODUCT-KEY.TXT at the top of the card (rb-cli put);
#   4. looks through the whole image for the key and overwrites what is left of it: the old copy of the
#      answer file stays in the free space of the volume when a file is rewritten;
#   5. looks again, and says so only when nothing is left.
# The key is never printed and never written to the log (IMAGE.strip.log, beside the image).
set -uo pipefail
IMG=${1:?usage: strip-product-key.sh IMAGE [OUT]}
OUT=${2:-}
RB=${RB_CLI:-rb-cli}
command -v "$RB" > /dev/null || { echo "strip-product-key: rb-cli not found (Rusty Backup; RB_CLI=path)"; exit 1; }
[ -f "$IMG" ] || { echo "strip-product-key: no file $IMG"; exit 1; }
case $(echo "$IMG" | tr A-Z a-z) in *.vmdk|*.qcow2|*.vhd|*.vhdx|*.xz|*.zst|*.gz)
    echo "strip-product-key: $IMG is not a raw image. Strip the raw .img and make this file from it again."; exit 1 ;; esac
if [ -n "$OUT" ]; then
    [ ! -e "$OUT" ] || { echo "strip-product-key: $OUT exists already"; exit 1; }
    cp --sparse=always "$IMG" "$OUT" || exit 1
    IMG=$OUT
fi
LOG=$IMG.strip.log
say() { echo "$*"; echo "$(date '+%F %T') $*" >> "$LOG"; }
umask 077
T=$(mktemp -d) || exit 1
trap 'find "$T" -type f -exec shred -u {} + 2>/dev/null; rm -rf "$T"' EXIT
say "strip-product-key: $IMG ($("$RB" --version 2>/dev/null))"

# 1. the answer file
SIF=
for d in arm64 arm i386; do
    if "$RB" get "$IMG@1" "/$d/winnt.sif" "$T/winnt.sif" > /dev/null 2>&1 && [ -s "$T/winnt.sif" ]; then SIF=/$d/winnt.sif; break; fi
done
[ -n "$SIF" ] || { say "   no winnt.sif in \\arm64, \\arm or \\i386 of the first partition: not a PiXP setup card?"; exit 1; }
KEY=$(tr -d '\r' < "$T/winnt.sif" | sed -n 's/^[[:space:]]*ProductKey[[:space:]]*=[[:space:]]*"\{0,1\}\([A-Za-z0-9]\{5\}\(-[A-Za-z0-9]\{5\}\)\{4\}\)"\{0,1\}[[:space:]]*$/\1/p' | head -1)
shred -u "$T/winnt.sif" 2>/dev/null
case $KEY in XXXXX-XXXXX-XXXXX-XXXXX-XXXXX) KEY= ;; esac

# 2. the ProductKey line becomes a comment with a placeholder
cat > "$T/edit.sh" <<'EOF'
#!/usr/bin/env bash
# (the editor rb-cli runs on the answer file)
perl -0pi -e '
  my $note = "; Setup asks for the Windows XP product key. To have it skip that page, take the\r\n"
           . "; semicolon off the next line and put your own key between the quotes.\r\n"
           . ";ProductKey = \"XXXXX-XXXXX-XXXXX-XXXXX-XXXXX\"\r\n";
  my $eol = /\r\n/ ? "\r\n" : "\n"; $note =~ s/\r\n/$eol/g;
  s/^[ \t]*ProductKey[ \t]*=[^\r\n]*\r?\n/$note/mi unless /^;ProductKey = "XXXXX/m;
' "$1"
EOF
chmod 700 "$T/edit.sh"
if [ -n "$KEY" ]; then
    "$RB" edit --editor "$T/edit.sh" "$IMG@1" "$SIF" >> "$LOG" 2>&1 || { say "   rb-cli edit of $SIF failed (see $LOG)"; exit 1; }
    say "   $SIF: the ProductKey line is now a comment with a placeholder"
else
    say "   $SIF holds no product key"
fi

# 3. the note for whoever gets the card
printf '%s\r\n' \
  'Windows XP product key' \
  '======================' \
  '' \
  'This card holds no product key. Setup asks for yours on its "Your Product Key" page.' \
  '' \
  'To have Setup skip that page, put your key in the answer file before you start:' \
  '' \
  "    ${SIF//\//\\}    (on this partition; any text editor)" \
  '' \
  'Find the line' \
  '' \
  '    ;ProductKey = "XXXXX-XXXXX-XXXXX-XXXXX-XXXXX"' \
  '' \
  'take the semicolon off its start and put your key between the quotes. The key is the one' \
  'printed on the Certificate of Authenticity of your own copy of Windows XP Professional.' \
  'A card with your key in it is yours alone: do not pass it on.' > "$T/PRODUCT-KEY.TXT"
"$RB" put --force "$IMG@1" "$T/PRODUCT-KEY.TXT" /PRODUCT-KEY.TXT >> "$LOG" 2>&1 && say "   \\PRODUCT-KEY.TXT put at the top of the card" || { say "   rb-cli put of PRODUCT-KEY.TXT failed (see $LOG)"; exit 1; }

# 4, 5. what is left of the key anywhere in the image (free space, an older copy): overwritten, then checked
if [ -n "$KEY" ]; then
    scan() { STRIP_KEY=$KEY python3 - "$IMG" "$1" <<'EOF'
import mmap, os, sys
key = os.environ['STRIP_KEY']; fix = sys.argv[2] == 'fix'; n = 0
with open(sys.argv[1], 'r+b' if fix else 'rb') as f:
    m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_WRITE if fix else mmap.ACCESS_READ)
    for k in (key, key.lower()):
        for pat in (k.encode('ascii'), k.encode('utf-16-le')):
            blank = pat.replace(b'-', b'\0\0\0').translate(bytes(88 if 48 <= c <= 57 or 65 <= c <= 90 or 97 <= c <= 122 else c for c in range(256))).replace(b'\0\0\0', b'-')
            i = m.find(pat)
            while i >= 0:
                n += 1
                if fix: m[i:i + len(pat)] = blank
                i = m.find(pat, i + 1)
    if fix: m.flush()
print(n)
EOF
    }
    N=$(scan fix) || { say "   the search of the image failed"; exit 1; }
    say "   $N more cop$([ "$N" = 1 ] && echo y || echo ies) of the key in the image overwritten"
    N=$(scan check) || { say "   the check of the image failed"; exit 1; }
    [ "$N" = 0 ] || { say "   THE KEY IS STILL IN THE IMAGE ($N places): do not give it away"; exit 1; }
fi
unset KEY
"$RB" fsck "$IMG@1" >> "$LOG" 2>&1 || say "   note: rb-cli fsck has remarks on the volume (see $LOG)"
say "   done: no product key in $IMG"
