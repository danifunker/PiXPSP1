# vintrdp: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # vintrdp, a Remote Desktop client for NT 4.0 Terminal Server, Windows 2000 and Server 2003 (and, over TLS and NLA,
    # Windows 10 and 11) that also connects to VNC servers, https://github.com/danifunker/vintrdp: its build for NT 4.0 on
    # ARM, from the newest release that has it (built there with ruststdwinnt4 and the PINT 4.0 SDK), into \APPS\VINTRDP,
    # with its LICENSE (GPL 3.0). In Programs > Apps (syssetup.inf), started in its folder.
    REPO=danifunker/vintrdp
    GET="vintrdp.exe=vintrdp-nt4-arm-*.exe LICENSE=/LICENSE"
    BUILD='perl -pi -e "s/\r*\$/\r/" LICENSE'
    DEST=APPS/VINTRDP
    FILES="vintrdp.exe LICENSE"
    ;;
arm64)
    # vintrdp (danifunker/vintrdp), the Remote Desktop and VNC client: its build for Windows XP on ARM64, with TLS (the
    # release's vintrdp-xp-arm64 archive, built there against the port's libraries), as it is, with its licence files.
    # In Programs > PiNT Apps (xpstartmenu.pl).
    DEST=NT4APPS/APPS/VINTRDP
    VER=1.0.33
    fetch() { gh release download v$VER -R danifunker/vintrdp -p "vintrdp-xp-arm64-$VER.zip" && unzip -q "vintrdp-xp-arm64-$VER.zip"; }
    build() { :; }
    put() { cp vintrdp.exe LICENSE.txt THIRD-PARTY-NOTICES.txt "$O/"; }
    ;;
esac
