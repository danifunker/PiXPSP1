# ubench: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm64"
case $PORT in
arm64)
    # UnixBench's portable harness (danifunker/byte-unixbench, UnixBench/portable) for the ARM64 port: its Makefile.nt,
    # unchanged, with the arith tests at /Od as build-pint.sh builds them (an optimizer removes their work). The
    # 32-bit card has the program twice (UnixBench\ubench-arm-pint.exe, the release's name); here once, ubench.exe.
    DEST=NT4APPS/UBENCH
    DROP="UnixBench/ubench-arm-pint.exe"
    fetch() { git clone -q https://github.com/danifunker/byte-unixbench . && git checkout -q 7613528fa9402f25249a9337048010f471c18528; }
    build() { (cd UnixBench/portable && "$A64" "nmake /nologo /f Makefile.nt ARITHFLAGS=/Od"); }
    put() { cp UnixBench/portable/ubench.exe "$O/"; }
    ;;
esac
