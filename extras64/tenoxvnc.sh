# TenoxVNC (tenox7/tenoxvnc) for the ARM64 port: its Makefile.w32, unchanged
DEST=NT4APPS/APPS/TENOXVNC
fetch() { git clone -q https://github.com/tenox7/tenoxvnc . && git checkout -q 701da5016f68ba6b8f22619352583d89679fe681; }
build() { "$A64" "nmake -nologo -f Makefile.w32"; }
put() { cp tenoxvnc.exe "$O/"; }
