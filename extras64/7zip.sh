# 7-Zip 9.20 for the ARM64 port: the source of 7-zip.org with the patches of danifunker/nt4ports (7zip/patches:
# the NT 4.0 port, then the ARM64 one; github.com at b002e59), built by its 7zip/arm64/build.sh with the kit (APPS64.md)
DEST=NT4APPS/APPS/7ZIP
fetch() {
    git clone -q https://github.com/danifunker/nt4ports nt4ports && git -C nt4ports checkout -q b002e5950aacec78c73d6fc102206e4627c1a848
    curl -fsSL -o 7z920.tar.bz2 https://www.7-zip.org/a/7z920.tar.bz2
    curl -fsSL -o lzma920.tar.bz2 https://www.7-zip.org/a/lzma920.tar.bz2
    printf "%s  %s\n" a151d8faced15ed3035f0aac43679b512dd66ae7885898cc2bc8a5823aad81fb 7z920.tar.bz2 \
        8ac221acdca8b6f6dd110120763af42b3707363752fc04e63c7bbff76774a445 lzma920.tar.bz2 | sha256sum -c --quiet -
    mkdir 7z920 lzma920; tar xjf 7z920.tar.bz2 -C 7z920; tar xjf lzma920.tar.bz2 -C lzma920; rm -f ./*.tar.bz2
    patch -p1 --binary -s < "$PWD/nt4ports/7zip/patches/7zip-9.20-nt4.diff"
    patch -p1 --binary -s < "$PWD/nt4ports/7zip/patches/7zip-9.20-arm64.diff"
}
build() { PIXPSP1=$(dirname "$(dirname "$(dirname "$A64")")") "$PWD/nt4ports/7zip/arm64/build.sh" 7z920; }
put() {
    local b=7z920/CPP/7zip
    cp $b/UI/Console/ARM64/7z.exe $b/UI/FileManager/ARM64/7zFM.exe $b/UI/GUI/ARM64/7zG.exe $b/Bundles/Alone/ARM64/7za.exe \
       $b/Bundles/Format7zF/ARM64/7z.dll $b/UI/Explorer/ARM64/7-zip.dll $b/Bundles/SFXWin/ARM64/7z.sfx \
       $b/Bundles/SFXCon/ARM64/7zCon.sfx "$O/"
    mkdir -p "$O/Formats"; cp $b/Archive/Rar5/ARM64/Rar5.dll "$O/Formats/"
}
