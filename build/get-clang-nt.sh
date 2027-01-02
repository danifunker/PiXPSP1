#!/usr/bin/env bash
# The compiler of the platforms Microsoft has none for (riscv64; later Alpha, MIPS, PowerPC): the fork of LLVM that
# writes Windows objects and exception tables for them, put where the build takes it from ($PIXP_BUILD/clang-nt).
#   build/get-clang-nt.sh DIR      DIR: its build directory (bin/clang, lib/clang), made as docs/new-ports-plan.md says
# Source: https://github.com/sjljeh/llvm-project, the commit below, with the patches of build/toolchains/clang:
# llvm-missing-includes.patch, llvm-msvc-lvalue-cast.patch and llvm-msvc-old-cxx.patch (tools/rv64/lvcast tests them), llvm-msvc-link.patch, llvm-riscv-cxx-eh3.patch, llvm-riscv-make-compressible.patch
# (tools/rv64/cxxeh). Nothing of this project
# goes back to it. Also builds winpath.so (build/toolchains/clang) in the build container.
set -euo pipefail
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../scripts/common.sh"
COMMIT=d1bab072e8453e7d582dcbb491a38d780aa168d0
S=${1:?usage: build/get-clang-nt.sh DIR}; D=$PIXP_BUILD/clang-nt
"$S/bin/clang" --version | grep -q "$COMMIT" || { echo "get-clang-nt: $S/bin/clang is not of commit $COMMIT"; exit 1; }
mkdir -p "$D/bin" "$D/lib"
for t in clang-24 lld llvm-ar llvm-cvtres llvm-nm llvm-objcopy llvm-objdump llvm-pdbutil llvm-rc llvm-readobj llvm-size llvm-symbolizer llvm-undname; do cp -p "$S/bin/$t" "$D/bin/$t.new"; mv -f "$D/bin/$t.new" "$D/bin/$t"; done      # (a build may be running one)
for t in clang clang++ clang-cl clang-cpp; do ln -sf clang-24 "$D/bin/$t"; done
ln -sf lld "$D/bin/lld-link"; ln -sf llvm-ar "$D/bin/llvm-lib"; ln -sf llvm-ar "$D/bin/llvm-dlltool"
rsync -a --delete "$S/lib/clang" "$D/lib/"
docker run --rm --user "$(id -u):$(id -g)" -v "$PIXP_REPO/build/toolchains/clang":/s:ro -v "$D":/d --entrypoint cc tenox7/msvc-arm32 -O2 -shared -fPIC -Wall -Wno-parentheses -o /d/winpath.so /s/winpath.c -ldl
(cd "$D" && { echo "$COMMIT"; sha256sum bin/clang-24 bin/lld; } > VERSION)
echo "get-clang-nt: $D"; cat "$D/VERSION"
