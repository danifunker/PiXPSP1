#!/usr/bin/env bash
# sign-driver.sh OUT.cat FILE...: a security catalog of a driver package (its INF, its .sys and whatever else the
# INF copies), signed with the PiXP developer test key (keys/), for Windows XP on the Raspberry Pi (PiXP).
# The INF names the catalog in its [Version] section (CatalogFile=NAME.cat) and the catalog ships beside it;
# a PiXP system that has the developer root (setup installs it) then takes the package as a signed one.
#
#   PIXP_SIGN_KEY, PIXP_SIGN_CERT, PIXP_SIGN_ROOT   another signer (its key in PEM, its certificate and its
#                                                    root in DER) in the place of the developer one
#   PIXP_MAKECAT                                     another copy of xpmakecat.pl
#
# Needs perl and openssl. The developer key is public: a signature made with it says that the files are the
# ones the catalog was made of, and nothing about who made it (README.md).
set -euo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
[ $# -ge 2 ] || { echo "usage: sign-driver.sh OUT.cat FILE..." >&2; exit 2; }
out=$1; shift
case $out in *.cat|*.CAT) ;; *) echo "sign-driver: the catalog must be named *.cat ($out)" >&2; exit 2 ;; esac
key=${PIXP_SIGN_KEY:-$H/keys/pixp-dev-signer.key}
cert=${PIXP_SIGN_CERT:-$H/keys/pixp-dev-signer.cer}
root=${PIXP_SIGN_ROOT:-$H/keys/pixp-dev-root.cer}
mk=${PIXP_MAKECAT:-$H/xpmakecat.pl}
[ -f "$mk" ] || mk=$H/../../tools/xpmakecat.pl
for f in "$key" "$cert" "$root" "$mk"; do [ -s "$f" ] || { echo "sign-driver: no $f" >&2; exit 1; }; done
inf=0
for f; do
    [ -f "$f" ] || { echo "sign-driver: no file $f" >&2; exit 1; }
    case $f in *.inf|*.INF) inf=1; grep -qi "^[[:space:]]*CatalogFile[^=]*=[[:space:]]*$(basename "$out")" "$f" ||
        echo "sign-driver: note: $f has no CatalogFile=$(basename "$out") in [Version]: setup will not look for the catalog" >&2 ;; esac
done
[ $inf = 1 ] || echo "sign-driver: note: no INF among the files: a driver package is signed with its INF in the catalog" >&2
perl "$mk" -osattr 2:5.1 -sign "$key" "$cert" "$root" "$out" "$@"
echo "sign-driver: $out ($# files, signer $(openssl x509 -inform DER -in "$cert" -noout -subject | sed 's/^subject= *//'))"
