# filezilla: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # FileZilla, the FTP and SFTP client, an unofficial port of FileZilla 2.2.32 to Windows NT 4.0,
    # https://github.com/danifunker/nt4ports (folder filezilla): the zip for ARM of the newest release that has one (built
    # there with the PINT 4.0 SDK), a folder with FileZilla, its SFTP helper, its map (to read a crash report with) and the
    # licences, into \APPS\FILEZILLA. In Programs > Apps (syssetup.inf), started in its folder, where it keeps its settings.
    REPO=danifunker/nt4ports
    GET="filezilla-*-nt4-arm.zip"
    DEST=APPS/FILEZILLA
    FILES="filezilla-*-nt4-arm/*"
    ;;
arm64)
    # FileZilla 2.2.32 for the ARM64 port: the source and port of danifunker/nt4ports (filezilla/, github.com at
    # b002e59), built by its nt4/build-arm64.sh against XP's own mfc42.dll
    DEST=NT4APPS/APPS/FILEZILLA
    fetch() { git clone -q https://github.com/danifunker/nt4ports nt4ports && git -C nt4ports checkout -q b002e5950aacec78c73d6fc102206e4627c1a848; }
    build() { PIXPSP1=$(dirname "$(dirname "$(dirname "$A64")")") nt4ports/filezilla/nt4/build-arm64.sh; }
    put() { local o=nt4ports/filezilla/out/arm64; cp $o/FileZilla.exe $o/FzSFtp.exe $o/FileZilla.map "$O/"; }
    ;;
esac
