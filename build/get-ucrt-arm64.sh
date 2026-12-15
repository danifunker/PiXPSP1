#!/usr/bin/env bash
# The static C run-time of the Windows SDK for ARM64 (libucrt.lib and its companions), beside the one for
# 32-bit ARM the image tenox7/msvc-arm32 installed: <msvc>/kits/Lib/<version>/ucrt/arm64. Only what is compiled
# against the compiler's own run-time and not XP's needs it: the Japanese IME (build/make-mzimeja.sh), which
# links libcmt, libcpmt, libvcruntime and libucrt statically. The port's own images link XP's run-time.
#
# Downloading accepts the Visual Studio Build Tools license (https://go.microsoft.com/fwlink/?LinkId=2179911):
# run with ACCEPT_MSVC_LICENSE=yes. One MSI of the SDK package ("Universal CRT Headers Libraries and Sources")
# and its cabinets, each checked by its sha256, as build/get-msvc-arm64.sh takes the assembler macros.
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
[ "${ACCEPT_MSVC_LICENSE:-}" = yes ] || { echo "get-ucrt-arm64: set ACCEPT_MSVC_LICENSE=yes (the Visual Studio Build Tools license)"; exit 2; }
. ./local.conf 2> /dev/null || true
M=$(readlink -f "${PIXP_BUILD:-$(cd ../../.. && pwd)}/nt35/msvc")
[ -d "$M/kits/Lib" ] || { echo "get-ucrt-arm64: no SDK libraries at $M/kits/Lib"; exit 1; }
if ls "$M"/kits/Lib/*/ucrt/arm64/libucrt.lib > /dev/null 2>&1 && [ "${FORCE:-0}" != 1 ]; then
    echo ">> the C run-time of the SDK for ARM64 (there already)"; exit 0
fi
C=$M/.ucrt-cache; mkdir -p "$C"
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$M":/opt/msvc -v "$C":/cache --entrypoint sh tenox7/msvc-arm32 -c '
set -eu
P=${SDK_PACKAGE:-Win10SDK_10.0.19041}
curl -sSfL https://aka.ms/vs/17/release/channel -o /cache/channel.json
curl -sSfL "$(jq -r ".channelItems[] | select(.type == \"Manifest\") | .payloads[0].url" /cache/channel.json)" -o /cache/vs.json
payload() {
  jq -r --arg p "$P" --arg f "Installers\\$1" ".packages[] | select(.id == \$p) | .payloads[]
    | select(.fileName == \$f) | \"\\(.sha256) \\(.url)\"" /cache/vs.json | head -1 > /cache/p
  read -r sha url < /cache/p || { echo "get-ucrt-arm64: $P has no $1" >&2; exit 1; }
  curl -sSfL "$url" -o "$2"
  echo "$sha  $2" | sha256sum -c --quiet -
}
m="Universal CRT Headers Libraries and Sources-x86_en-us.msi"
mkdir -p /cache/sdk /cache/x
payload "$m" "/cache/sdk/$m"
msiinfo export "/cache/sdk/$m" Media | tr -d "\r" | awk -F"\t" "NR > 3 && \$4 != \"\" && \$4 !~ /^#/ {print \$4}" > /cache/cabs
while read -r c; do [ -f "/cache/sdk/$c" ] || payload "$c" "/cache/sdk/$c"; done < /cache/cabs
msiextract -C /cache/x "/cache/sdk/$m" > /dev/null
find /cache/x -ipath "*/ucrt/arm64/*.lib" > /cache/found
[ -s /cache/found ] || { echo "get-ucrt-arm64: no ucrt/arm64 libraries in $m" >&2; find /cache/x -iname "libucrt*" | head -20 >&2; exit 1; }
v=$(ls /opt/msvc/kits/Lib | tail -1)
mkdir -p /opt/msvc/kits/Lib/$v/ucrt/arm64
while read -r f; do cp "$f" /opt/msvc/kits/Lib/$v/ucrt/arm64/; done < /cache/found
' || exit 1
rm -rf "$C"
ls -la "$M"/kits/Lib/*/ucrt/arm64/
