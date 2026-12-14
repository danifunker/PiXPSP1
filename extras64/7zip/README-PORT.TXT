7-Zip 9.20 for Windows XP on ARM64 (PiXPSP1; unofficial port, not from Igor Pavlov).
Keep 7zFM.exe, 7zG.exe, 7z.exe and 7z.dll together, with the Formats folder.
7zFM.exe is the file manager; 7z.exe the command line. 7za.exe stands alone
but doesn't load Formats\Rar5.dll. 7-zip.dll is the Explorer menu: it must be
registered, and hasn't been tested.
Formats\Rar5.dll adds RAR5 extraction, based on libarchive's reader. Encrypted
files, multi-volume sets and links report Unsupported Method.
Licences: License.txt, copying.txt, unRarLicense.txt, Formats\LICENSE-RAR5.TXT.
Source and changes: github.com/danifunker/nt4ports, 7zip (patches, arm64/build.sh).

This build: ARM64, with the tools/apps64 kit of PiXPSP1 (XP's own msvcrt.dll).
