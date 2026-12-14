# WiNTown (tenox7/wintown, with its submodule micropolis) for the ARM64 port: unchanged upstream, its Makefile.
# (The subclassing that would cut a pointer to 32 bits is only compiled for NT 3.x, OLD_NT in gdifix.h.)
DEST=NT4APPS/GAMES/WINTOWN
fetch() {
    git clone -q https://github.com/tenox7/wintown . && git checkout -q 10a1452668e019f97fa398c52ccae33c10ef1964
    git submodule -q update --init
}
build() { "$A64" "nmake -nologo"; }
put() { cp wintown.exe "$O/"; }
