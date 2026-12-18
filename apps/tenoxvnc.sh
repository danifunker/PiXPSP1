# tenoxvnc: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # TenoxVNC, a VNC viewer, https://github.com/tenox7/tenoxvnc: its build for PINT 4.0, from the newest release that has
    # it (built there with the PINT 4.0 SDK), into \APPS\TENOXVNC, with the licenses of that release: TenoxVNC's (GPL 2.0)
    # and those of its zlib and IJG JPEG decoders. In Programs > Apps and on the desktop (syssetup.inf).
    REPO=tenox7/tenoxvnc
    GET="tenoxvnc.exe=tenoxvnc-pint40-arm.exe LICENCE.TXT=/LICENCE.TXT LICENSE.zlib=/LICENSE.zlib README.jpeg=/README.jpeg"
    BUILD='perl -pi -e "s/\r*\$/\r/" LICENCE.TXT LICENSE.zlib README.jpeg'
    DEST=APPS/TENOXVNC
    FILES="tenoxvnc.exe LICENCE.TXT LICENSE.zlib README.jpeg"
    ;;
arm64)
    # TenoxVNC (tenox7/tenoxvnc) for the ARM64 port: its Makefile.w32, unchanged
    DEST=NT4APPS/APPS/TENOXVNC
    fetch() { git clone -q https://github.com/tenox7/tenoxvnc . && git checkout -q 701da5016f68ba6b8f22619352583d89679fe681; }
    build() { "$A64" "nmake -nologo -f Makefile.w32"; }
    put() { cp tenoxvnc.exe "$O/"; }
    ;;
esac
