# vintrdp (danifunker/vintrdp), the Remote Desktop and VNC client: its build for Windows XP on ARM64, with TLS (the
# release's vintrdp-xp-arm64 archive, built there against the port's libraries), as it is, with its licence files.
# In Programs > PiNT Apps (xpstartmenu.pl).
DEST=NT4APPS/APPS/VINTRDP
VER=1.0.33
fetch() { gh release download v$VER -R danifunker/vintrdp -p "vintrdp-xp-arm64-$VER.zip" && unzip -q "vintrdp-xp-arm64-$VER.zip"; }
build() { :; }
put() { cp vintrdp.exe LICENSE.txt THIRD-PARTY-NOTICES.txt "$O/"; }
