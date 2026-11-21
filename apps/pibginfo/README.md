# PiBGInfo

Writes what the machine is on the desktop wallpaper: computer, user, machine, system version,
processors, memory, display, addresses, fixed disks, and when the system started.

    pibginfo [/tl | /tr | /bl | /br] [/restore]

- `/tl /tr /bl /br`: the corner of the text (top right by default).
- `/restore`: the wallpaper as it was before the first run.

It draws on the wallpaper of the user (a `.bmp`; tiled, stretched or centered as the desktop has
it) or on the colour of the desktop, saves `pibginfo.bmp` in the profile directory and makes it
the wallpaper. Run it again to refresh: it remembers the original under
`HKEY_CURRENT_USER\Software\PiBGInfo` and draws on that. A shortcut in the Startup group
refreshes it at every logon.

One C file on the Win32 of Windows NT 4.0 (ANSI entry points, Windows Sockets 1.1), so it builds
for every machine NT ran on and those it runs on now:

- NT build environment (MIPS, Alpha, PowerPC, x86; SDK or DDK): `build` in this directory.
- A compiler by hand, any machine:
  `cl -O1 pibginfo.c -link -subsystem:windows kernel32.lib user32.lib gdi32.lib advapi32.lib wsock32.lib`
- The port's SDK (ARM): `sdk/xpcc.sh -windows -o PiBGInfo.exe pibginfo.c wsock32.lib`

## Settings

`PiBGInfo.ini`, beside the program or in the Windows directory (the one here is the default written
out): `[Lines]` names what is shown and in which order, as `Label=item` (the items: `computer user
machine system processors memory display address disks started`; anything else is text, shown as it
is with environment variables expanded); `[Options]` has the corner, the font, its size and the two
colours. A corner on the command line wins over the file.

Not done: wallpapers that are not `.bmp` are not drawn under the text (the colour of the desktop
is).
