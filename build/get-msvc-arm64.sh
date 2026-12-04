#!/usr/bin/env bash
# The Microsoft C of the ARM64 build (ARM64.md): MSVC 14.44 for ARM64, the x64-hosted compiler, assembler
# (armasm64), librarian and linker, added to the MSVC directory the ARM32 build already has (the image
# tenox7/msvc-arm32 installed its ARM32 toolset there; its fetch-msvc.sh does the download here too).
#
#   <msvc>/VC/Tools/MSVC/<version>/bin/Hostx64/arm64    the tools
#   <msvc>/VC/Tools/MSVC/<version>/lib/arm64            the compiler's own libraries
#
# Downloading accepts the Visual Studio Build Tools license (https://go.microsoft.com/fwlink/?LinkId=2179911):
# run with ACCEPT_MSVC_LICENSE=yes. Of the Windows SDK only the assembler macros of ARM64 are taken (kxarm64.h,
# kxarm64unw.h, ksarm64.h of "Windows SDK Desktop Headers arm64", beside the kxarm.h the ARM32 build has in
# <msvc>/kits/Include/<version>/shared); the port builds its own libraries.
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
[ "${ACCEPT_MSVC_LICENSE:-}" = yes ] || { echo "get-msvc-arm64: set ACCEPT_MSVC_LICENSE=yes (the Visual Studio Build Tools license)"; exit 2; }
. ./local.conf 2> /dev/null || true
M=$(readlink -f "${PIXP_BUILD:-$(cd ../../.. && pwd)}/nt35/msvc")
[ -d "$M/VC/Tools/MSVC" ] || { echo "get-msvc-arm64: no MSVC directory at $M"; exit 1; }
if ls -d "$M"/VC/Tools/MSVC/*/bin/Hostx64/arm64/cl.exe > /dev/null 2>&1 && ls "$M"/kits/Include/*/shared/kxarm64.h > /dev/null 2>&1 \
   && [ "${FORCE:-0}" != 1 ]; then
    echo ">> MSVC for ARM64 (there already)"; exit 0
fi
C=$M/.vsix-cache; mkdir -p "$C"
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$M":/opt/msvc -v "$C":/cache --entrypoint sh tenox7/msvc-arm32 -c '
set -eu
P=${SDK_PACKAGE:-Win10SDK_10.0.19041}
V=${MSVC_VERSION:-14.44.17.14}
curl -sSfL https://aka.ms/vs/17/release/channel -o /cache/channel.json
curl -sSfL "$(jq -r ".channelItems[] | select(.type == \"Manifest\") | .payloads[0].url" /cache/channel.json)" -o /cache/vs.json
ls /opt/msvc/VC/Tools/MSVC/*/bin/Hostx64/arm64/cl.exe > /dev/null 2>&1 || \
CACHE=/cache/vsix fetch-msvc.sh /cache/vs.json /opt/msvc \
    Microsoft.VC.$V.Tools.HostX64.TargetARM64.base Microsoft.VC.$V.Tools.HostX64.TargetARM64.Res.base \
    Microsoft.VC.$V.CRT.ARM64.Desktop.base
# The assembler macros: one MSI of the SDK package and its cabinets, each checked by its sha256.
payload() {
  jq -r --arg p "$P" --arg f "Installers\\$1" ".packages[] | select(.id == \$p) | .payloads[]
    | select(.fileName == \$f) | \"\\(.sha256) \\(.url)\"" /cache/vs.json | head -1 > /cache/p
  read -r sha url < /cache/p || { echo "get-msvc-arm64: $P has no $1" >&2; exit 1; }
  curl -sSfL "$url" -o "$2"
  echo "$sha  $2" | sha256sum -c --quiet -
}
m="Windows SDK Desktop Headers arm64-x86_en-us.msi"
mkdir -p /cache/sdk /cache/x
payload "$m" "/cache/sdk/$m"
msiinfo export "/cache/sdk/$m" Media | tr -d "\r" | awk -F"\t" "NR > 3 && \$4 != \"\" && \$4 !~ /^#/ {print \$4}" > /cache/cabs
while read -r c; do [ -f "/cache/sdk/$c" ] || payload "$c" "/cache/sdk/$c"; done < /cache/cabs
msiextract -C /cache/x "/cache/sdk/$m" > /dev/null
find /cache/x -path "*/shared/k[sx]arm64*.h" > /cache/found
[ -s /cache/found ] || { echo "get-msvc-arm64: no kxarm64.h in $m" >&2; find /cache/x -iname "*arm64*" | head -20 >&2; exit 1; }
while read -r f; do
  d=/opt/msvc/kits/Include/$(printf "%s" "$f" | sed "s@.*/Include/@@"); mkdir -p "$(dirname "$d")"; cp "$f" "$d"; echo "$d"
done < /cache/found
' || exit 1
rm -rf "$C"
ls -d "$M"/VC/Tools/MSVC/*/bin/Hostx64/arm64/cl.exe "$M"/kits/Include/*/shared/k[sx]arm64*.h
