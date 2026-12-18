# coolplayer: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # CoolPlayer, an MP3 and Ogg Vorbis player, https://github.com/tenox7/coolplayer: its build for PINT 4.0, from the
    # newest release that has it (built there with the PINT 4.0 SDK), into \APPS\COOLPLAYER, with the licenses of that
    # release: CoolPlayer's (GPL 2.0) and those of its Ogg and Vorbis decoders. In Programs > Apps and on the desktop
    # (syssetup.inf).
    REPO=tenox7/coolplayer
    GET="coolplayer.exe=coolplayer-arm-pint40.exe COPYING=/COPYING COPYING.ogg=/ogg/COPYING COPYING.vorbis=/vorbis/COPYING"
    BUILD='perl -pi -e "s/\r*\$/\r/" COPYING COPYING.ogg COPYING.vorbis'
    DEST=APPS/COOLPLAYER
    FILES="coolplayer.exe COPYING COPYING.ogg COPYING.vorbis"
    ;;
arm64)
    # CoolPlayer 2.19 (tenox7/coolplayer) for the ARM64 port: the branch arm64 of the local clone (repos/coolplayer:
    # pointer-sized window words, to be offered to tenox7), its Makefile with msvcrt.dll in place of -MT
    DEST=NT4APPS/APPS/COOLPLAYER
    fetch() { git clone -q -b arm64 "$REPOS/coolplayer" .; }
    build() { "$A64" 'nmake -nologo "CFLAGS=-nologo -c -MD -Ox -DWIN32 -DNDEBUG"'; }
    put() { cp coolplayer.exe "$O/"; }
    ;;
esac
