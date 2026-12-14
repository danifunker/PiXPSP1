ScummVM 2.9.1 for Windows XP on ARM64 (PiXPSP1) (unofficial port).
ScummVM runs classic adventure and role-playing games from their original data files.
This is ScummVM 2.9.1 built with SDL 1.2.15 (GDI and waveOut, no DirectX) and zlib by
scummvm-2.9/ (arm64/build.sh) in github.com/danifunker/nt4ports. Built, not run.

Run scummvm.exe and use Add Game, or from a prompt:
  scummvm --path=C:\games\tentacle --auto-detect
No game is included. Keep scummvm.ini beside scummvm.exe: it makes ScummVM keep its
settings, saved games and log (scummvm.log) in this folder.

Engines built in:
scumm scumm_7_8 he access adl agi agos agos2 bbvs cge cge2 chewy cine composer cruise 
dgds draci drascula dreamweb efh gnap gob griffon groovie hopkins hugo illusions 
kingdom kyra lol eob lab lure made mads mm mm1 xeen mohawk riven myst mortevielle 
neverhood parallaction pegasus pink plumbers prince private queen saga ihnm sci sci32 
sherlock sky startrek supernova sword1 sword2 teenagent tinsel toltecs tony toon touche 
trecision tsage tucker twine voyeur 
Not built in: MP3, Ogg Vorbis, FLAC, MPEG-2, Theora, JPEG and PNG decoding, FreeType,
OpenGL and 3D, the MT-32 emulator, translations, text to speech and networking; nor the
engines that need them. Games or files that need those won't run or play those parts.

If a game stops on its first screen (Sierra's games do this in QEMU, whose Raspberry Pi has
no sound), the sound device takes sound but doesn't play it: run scummvm-nosound.bat.
Ctrl+Q doesn't quit a game; the window's close button and Alt+F4 do.

Tested on PINT 4.0 in QEMU (raspi2b): the launcher; Day of the Tentacle (SCUMM), Flight of
the Amazon Queen, Simon the Sorcerer (AGOS), Gobliiins (Gob) and Gold Rush! (AGI) start and
play; Conquests of the Longbow (SCI) reaches its menu with no sound. Not tried on a real
Raspberry Pi yet, and nobody has listened to the sound.
Licences: COPYING.TXT (ScummVM, GPL v3 or later), COPYRIGHT.TXT, LICENSES\ (code in
ScummVM under other licences), COPYING-SDL.TXT (SDL, LGPL v2.1), COPYING-ZLIB.TXT (zlib).
SDL and zlib are linked statically; their source and ScummVM's are in scummvm-2.9.1-nt4-src.zip.
