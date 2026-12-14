FileZilla 2.2.32 for Windows XP on ARM64 (PiXPSP1)
==================================================

An unofficial port of FileZilla 2.2.32 by Tim Kosse, from github.com/danifunker/nt4ports
(folder filezilla, nt4/build-arm64.sh). FileZilla is free software under the GNU General Public
License, version 2 or later: see LICENSE.TXT.

Files
-----
FileZilla.exe   the program, with XP's own MFC (mfc42.dll) and C run-time (msvcrt.dll)
FzSFtp.exe      its SFTP helper: keep it beside FileZilla.exe
FileZilla.map   the linker's map of this build, to read FileZilla-crash.txt with
LICENSE.TXT     the GPL
ZLIB.TXT        zlib's licence

FileZilla keeps its settings in FileZilla.xml beside FileZilla.exe, or in the registry.
If it crashes, FileZilla-crash.txt beside it says where (64-bit addresses on this build).

This build: ARM64, Microsoft C 19 with the tools/apps64 kit of PiXPSP1. Built, not run.

Limits
------
- No FTP over SSL/TLS, no Kerberos, host names in ASCII only.
- English only, and no help file.
