Neko Project II (C version, GDI) for Windows XP on ARM64 (PiXPSP1; unofficial port).
A PC-9801 emulator by Yui and the NP2 developer team, version 0.81a, from spaztron64's
np2_gdi (github.com/spaztron64/np2_gdi, commit ac36bf2), which draws with GDI and plays sound
with waveOut, so it needs no DirectX. Built on Linux from that source, with 64-bit fixes (np2_gdi/patches/np2_gdi-arm64.diff), by
np2_gdi/ in github.com/danifunker/nt4ports; the source is in np2_gdi-0.81a-nt4-src.zip.

Run np2.exe, then FDD1 > Open to insert a disk image (.d88, .d98, .fdi, or raw: .xdf, .hdm)
and Emulate > Reset. No disk images or ROMs are included. Without FONT.ROM, np2 makes its
font from the Windows fonts on first run (font.tmp). Settings are kept in np2.cfg beside it.

This build: ARM64, with the tools/apps64 kit of PiXPSP1 (XP's own msvcrt.dll). Built, not run.
Sound, the settings dialogs and hard disk images have not been tested on any CPU.
Licence: LICENSE.TXT (Neko Project II's terms of use).
