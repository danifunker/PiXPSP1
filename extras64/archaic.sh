# Archaic (tenox7/archaic) for the ARM64 port: the sources its src/mknt builds, unchanged, compiled as mknt does
# for the other CPUs, against msvcrt.dll (a console program that opens a window, as on NT)
DEST=NT4APPS/APPS/ARCHAIC
fetch() { git clone -q https://github.com/tenox7/archaic . && git checkout -q 4cbbe1285f14aa3a2d73c4ffe23397a87b70cef6; }
build() {
    rm -rf b; mkdir b
    (cd src && cp main.c html.c http.c gif.c pic.c update.c ntwin.c nwin.c archaic.h candle.h archaic.rc archaic.ico ../b/)
    (cd b && "$A64" "cl -nologo -Ox -W3 -DWIN32 -c main.c html.c http.c gif.c pic.c update.c ntwin.c nwin.c && rc -r archaic.rc && link -nologo -out:archaic.exe -subsystem:console main.obj html.obj http.obj gif.obj pic.obj update.obj ntwin.obj nwin.obj archaic.res user32.lib gdi32.lib wsock32.lib kernel32.lib")
}
put() { cp b/archaic.exe "$O/"; }
