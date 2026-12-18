# wincdemu: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32|arm64)
    # WinCDEmu 4.1 (sysprogs/WinCDEmu, LGPL) for both ports: the virtual CD/DVD drive of ISO, CUE, NRG, MDS, CCD and
    # IMG images, with BazisLib and STLport-kernel (sysprogs, the libraries its build names) and WTL 8.0 (the version
    # it names, the last for XP's ATL 3.0). The changes: patches/*.diff of the port in pixpports (the ARM64 and ARM
    # sections of the INF, ATL 3.0, XP's SDK and DDK); the builds: wincdemu/build-sys.sh of pixpports (the driver, against the
    # port's DDK: tools/apps64/mkddk.sh) and build-app.sh (the programs; their COM stubs by the port's XP
    # MIDL: tools/apps64/mkmidl.sh). wcdsetup.exe does what WinCDEmu's installer does (wcdsetup.cpp there).
    # WINCDEMU\  vmnt64.exe (the mounter: double-click an image, "vmnt64 /settings"), batchmnt64.exe,
    # wcdsetup.exe, BazisVirtualCDBus.inf, readme.txt, langfiles\
    # WINCDEMU\arm64\  BazisVirtualCDBus.sys, WinCDEmuContextMenu.dll, VirtualAutorunDisabler.exe,
    # VirtualAutorunDisablerPS.dll
    # For the 32-bit ARM port (A64_CPU=arm DISK64=... build/get-apps.sh arm64 wincdemu): vmnt.exe, batchmnt.exe and arm\,
    # as WinCDEmu's x86 build names them.
    DEST=NT4APPS/APPS/WINCDEMU
    # (the port itself, the patches, the build scripts and wcdsetup, is in danifunker/pixpports, wincdemu/: taken
    # at a fixed commit like the sources. fetch and build run in the source directory of the recipe)
    PORTREV=5d1770d2d598dca6af0ba38c74aa2056a97d2d18
    fetch() {
        W=$PWD/pixpports/wincdemu
        git clone -q https://github.com/danifunker/pixpports pixpports && git -C pixpports checkout -q $PORTREV || return 1
        for r in WinCDEmu:07e0924d51f6e7fdfb316143de810be085123c6d BazisLib:7363a16ad27b8b79d1d13855befe686ad3abb534 \
                 stlport-kernel:a0ad0144bc4bccd3d6990512415157b383870670; do
            git clone -q https://github.com/sysprogs/${r%%:*} ${r%%:*} && git -C ${r%%:*} checkout -q ${r#*:} || return 1
            git -C ${r%%:*} apply --whitespace=nowarn "$W/patches/${r%%:*}.diff" || return 1
        done
        curl -sSfL -o wtl.zip 'https://downloads.sourceforge.net/project/wtl/WTL%208.0/WTL%208.0%20Final/WTL80_7161_Final.zip' || return 1
        echo "6fecf359545e38bf828b96f8ef22d33a11d58f0b8a5cde04a0cc4f3fe930d823  wtl.zip" | sha256sum -c --quiet - || return 1
        mkdir wtl80 && (cd wtl80 && unzip -q ../wtl.zip include/*) && rm wtl.zip
    }
    build() {
        W=$PWD/pixpports/wincdemu
        rm -rf inc && cp -r "$W/inc" "$W"/build-sys.sh "$W"/build-app.sh "$W"/a64wcdk.c "$W"/vcxfiles.pl "$W"/strgen.pl "$W"/wcdsetup.cpp .
        "$A64" 'bash build-sys.sh' || return 1
        "$A64" 'bash build-app.sh' || return 1
    }
    put() {
        # (a function the runner calls does not stop at the first error of set -e: each step checked)
        if [ "${A64_CPU:-arm64}" = arm ]; then MC=arm X=; else MC=arm64 X=64; fi
        mkdir -p "$O/$MC" "$O/langfiles"
        cp vmnt$X.exe batchmnt$X.exe wcdsetup.exe WinCDEmu/BazisVirtualCDBus/BazisVirtualCDBus.inf "$O/" || return 1
        cp BazisVirtualCDBus.sys $MC/WinCDEmuContextMenu.dll $MC/VirtualAutorunDisabler.exe $MC/VirtualAutorunDisablerPS.dll "$O/$MC/" || return 1
        cp WinCDEmu/_distr/langfiles/*.lng "$O/langfiles/" || return 1
        tr -d '\r' < WinCDEmu/_distr/readme.txt | sed 's/$/\r/' > "$O/readme.txt"
        cp WinCDEmu/LICENSE "$O/LICENSE.txt"
    }
    ;;
esac
