#!/usr/bin/env bash
# mesa-gen.sh: the sources Mesa generates, made once outside the build (the user, 2026-11-30: "Yes one-off
# then port the script into perl"). Mesa writes part of its sources with Python scripts (Mako templates)
# under Meson; the build of the port has no Python, so this runs Mesa's own configuration and generators
# in a container that is thrown away (the python image of Docker, with Meson, Mako and the libraries the
# Linux configuration asks for), for the configuration nearest the port's: the v3d, vc4 and software Gallium
# drivers, no window system. What it leaves in OUT:
#   build/                  the generated sources, where Mesa's build puts them (src/...), and
#   build/compile_commands.json   every source that configuration compiles, with its options
#   generators.lst          the Python scripts that were run: the list to port to Perl
#                           (third_party/mesa/GENERATORS.lst is a copy). A port is right when it
#                           writes the same bytes as the script it replaces wrote here.
# Usage: tools/mesa-gen.sh [MESA-TREE [OUT]]   (default pixp-src/mesa/mesa-24.0.9, pixp-build/mesa-gen)
set -euo pipefail
SRC=${1:-$HOME/pixp-src/mesa/mesa-24.0.9}; OUT=${2:-$HOME/pixp-build/mesa-gen}
[ -f "$SRC/meson.build" ] || { echo "mesa-gen: no Mesa tree at $SRC"; exit 1; }
mkdir -p "$OUT"
docker run --rm -v "$SRC":/src:ro -v "$OUT":/out python:3.12 bash -c '
set -e
apt-get update -qq > /dev/null 2>&1
apt-get install -y -qq libdrm-dev libexpat1-dev zlib1g-dev bison flex ninja-build pkg-config > /dev/null 2>&1
pip install -q "meson==1.3.2" mako pyyaml packaging 2>&1 | tail -1
rm -rf /out/build
meson setup /out/build /src -Dgallium-drivers=v3d,vc4,swrast -Dvulkan-drivers= -Dplatforms= -Dglx=disabled \
    -Degl=disabled -Dgbm=disabled -Dgles1=disabled -Dgles2=disabled -Dllvm=disabled -Dosmesa=true \
    -Dshared-glapi=enabled -Dvalgrind=disabled -Dlibunwind=disabled -Dzstd=disabled -Dbuildtype=release \
    > /out/setup.log 2>&1 || { tail -15 /out/setup.log; exit 1; }
cd /out/build
ninja -t targets all | grep CUSTOM_COMMAND | cut -d: -f1 |
    grep -v "meson-internal\|meson-test\|^test\|symbols-check\|sparc\|x86" > /out/custom.targets
ninja -k 0 $(cat /out/custom.targets) > /out/gen.log 2>&1 || true
tail -1 /out/gen.log
grep -o "/src/[A-Za-z0-9_/.-]*\.py" build.ninja | sort -u | sed "s|^/src/||" > /out/generators.lst
chown -R '"$(id -u):$(id -g)"' /out
'
echo "mesa-gen: $(find "$OUT/build" -type f \( -name "*.c" -o -name "*.h" -o -name "*.cpp" \) ! -path "*/meson-*" | wc -l) generated sources, $(wc -l < "$OUT/generators.lst") generator scripts"
