# scripts/build/porting

Aids for moving source to another architecture: they read a build log and show or fix one class of error across many files.

Every shell script sources `scripts/common.sh` for its paths (`$PIXP_BUILD`, `$PIXP_LOGS`, ...) and names its
usage in its first comment lines.

| Script | What it does | Why it was written |
|---|---|---|
| `argcast.pl` | For each C2664 error of a build log, shows the call and the types involved. | 64-bit porting: hundreds of pointer-size argument errors had to be reviewed in bulk. |
| `c4312.pl` | Lists, and optionally fixes, the C4312 errors of a build log (a 32-bit value cast to a pointer). | The same, for the most common 64-bit truncation error. |
| `ed.pl` | Literal, line-ending-preserving replacements in a file from a small spec on standard input. | Tree files mix CRLF and LF; sed and editors kept breaking them. |
| `mfcdef.pl` | Makes MFC's export lists for the port from its sources. | MFC's own `.def` files name x86 decorated names. |
| `mfcsync.pl` | Brings the definitions in MFC's sources to the declarations of newer headers. | MFC 4.2 comes from the VC6 media and had to match XP's headers. |
