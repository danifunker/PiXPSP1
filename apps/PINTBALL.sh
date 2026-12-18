# PINTBALL: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # Pinball, 3D Pinball for Windows - Space Cadet (PINTBALL, a Win32 port of SpaceCadetPinball),
    # https://github.com/tenox7/PINTBALL: the zip of the newest release that has one (built there with the PINT 4.0 SDK), a
    # folder with the game and its data, into \GAMES\PINTBALL. In Accessories > Games (syssetup.inf), where NT 4.0 had its
    # Pinball.
    REPO=tenox7/PINTBALL
    GET="PINTBALL-*-PINT-ARM.zip"
    DEST=GAMES/PINTBALL
    FILES="PINTBALL/*"
    ;;
arm64)
    # PINTBALL (tenox7/PINTBALL) for the ARM64 port: the branch arm64 of the local clone (repos/PINTBALL: DWORD_PTR for
    # the MCI and wave parameters, INT_PTR dialog procedures, SetWindowLongPtrW; to be offered to tenox7), its pint.mak
    # with the kit's win32.mak
    DEST=NT4APPS/GAMES/PINTBALL
    fetch() { git clone -q -b arm64 "$REPOS/PINTBALL" .; }
    build() { (cd SpaceCadetPinball && "$A64" "nmake -nologo -f pint.mak"); }
    put() { cp SpaceCadetPinball/PINTBALL.EXE "$O/"; }
    ;;
esac
