# Notepad++ 3.3 for the ARM64 port: the source package of 2005 (kept on BigDisk with the NT 4.0 port's sources,
# nt4work/ports/src/nt4-port-sources/notepad++), with the NT 4.0 and the ARM64 patches of danifunker/nt4ports
# (local clone repos/nt4ports, branch arm64), built by its notepad++/arm64/build.sh
DEST=NT4APPS/APPS/NOTEPADPP
NPPZIP=${NPPZIP:-/run/media/dani/BigDisk/nt4work/ports/src/nt4-port-sources/notepad++/npp.3.3.src-original.zip}
fetch() {
    echo "088d0b81078f3b3b3780dfa5ae3726a883e34c31c90e47d839400028117d2aae  $NPPZIP" | sha256sum -c --quiet -
    mkdir src && (cd src && unzip -q "$NPPZIP" && patch -p1 --binary -s < "$REPOS/nt4ports/notepad++/patches/npp33-nt4.diff" &&
        patch -p1 --binary -s < "$REPOS/nt4ports/notepad++/patches/npp33-arm64.diff")
}
build() { PIXPSP1=$(dirname "$(dirname "$(dirname "$A64")")") "$REPOS/nt4ports/notepad++/arm64/build.sh" src; }
put() { cp src/PowerEditor/src/obj/notepad++.exe src/scintilla/bin/SciLexer.dll "$O/"; }
