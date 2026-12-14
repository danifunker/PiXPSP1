# PINTBALL (tenox7/PINTBALL) for the ARM64 port: the branch arm64 of the local clone (repos/PINTBALL: DWORD_PTR for
# the MCI and wave parameters, INT_PTR dialog procedures, SetWindowLongPtrW; to be offered to tenox7), its pint.mak
# with the kit's win32.mak
DEST=NT4APPS/GAMES/PINTBALL
fetch() { git clone -q -b arm64 "$REPOS/PINTBALL" .; }
build() { (cd SpaceCadetPinball && "$A64" "nmake -nologo -f pint.mak"); }
put() { cp SpaceCadetPinball/PINTBALL.EXE "$O/"; }
