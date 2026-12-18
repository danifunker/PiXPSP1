# apps

The programs a PiXP setup card carries beside Windows (`\NT4APPS`, `\PIXPPORTS`): one recipe each, for one or
both ports. `build/get-apps.sh PORT` gets them; the card builds copy the result to the root of the card and
`tools/xpstartmenu.pl` gives every program a Start menu item.

    build/get-apps.sh list              every recipe, its ports, and how each port gets it
    build/get-apps.sh arm64             all programs of the ARM64 card
    build/get-apps.sh arm32 puttyNT     one program of the 32-bit ARM card
    CHECK=1 build/get-apps.sh arm32     report newer releases, download nothing

## A recipe

`apps/NAME.sh` names the ports the program exists for and, per port, how it is got. The two ports differ only
inside their sections:

    PORTS="arm32 arm64"
    case $PORT in
    arm32)
        # taken ready-made from a GitHub release (the format of PINT's extras)
        REPO=OWNER/NAME
        GET="name-*-arm.zip"            # NAME=PATTERN a file; PATTERN a .zip, unpacked; NAME=/PATH a file of the repository
        DEST=APPS/NAME                  # under \NT4APPS
        FILES="name-*-arm/*"            # what goes there
        ;;
    arm64)
        # built from source with the kit (tools/apps64, APPS64.md)
        DEST=NT4APPS/APPS/NAME
        fetch() { git clone -q https://github.com/OWNER/NAME .; }      # the source, into the current directory
        build() { "$A64" "nmake -nologo CPU=ARM64"; }                  # $A64 runs a command with the compiler set up
        put()   { cp name.exe "$O/"; }                                 # what was built, into $O
        ;;
    esac

- **`PORTS`** is the whole answer to "which port": `"arm64"`, `"arm32"` or both. A recipe that does not name
  the port being made is skipped.
- Either kind works for either port. A program with one section for both writes `arm32|arm64)` and looks at
  `$PORT` (or `$A64_CPU`) where it must, as `wincdemu.sh` does.
- A release recipe may set `BUILD`, a command run where the files are. Each downloaded file is checked against
  the SHA-256 GitHub has of it; a program is fetched again only when its release or its recipe changes.
- A source recipe may set `ONLY` (the files it makes in a directory shared with other programs) and `DROP`
  (programs of the 32-bit directory that have no counterpart). What is not a program (licences, data) is taken
  from the 32-bit card's directory of the same name; `apps/NAME/`, when there is one, is laid over the result.
  Every image must be of the port's architecture and of XP's subsystem version, or nothing is written.

## A program of your own, without a recipe here

As with PINT: build it, put it in a GitHub release with the port in the file name, and name the repository when
the programs are fetched.

    APPS="OWNER/NAME OWNER/OTHER" build/get-apps.sh arm64

Of each repository the newest release (no draft, no pre-release) with one file named `*pixp-arm64*.zip` or
`*pixp-arm64*.exe` (`pixp-arm32` for the 32-bit port) is taken and checked against GitHub's SHA-256. A zip is
unpacked into `\NT4APPS\APPS\NAME`; an exe goes there as it is. A release can carry both ports' files; each
card takes its own. Only programs whose licence allows giving them away with the card.

To have a program on every card, add a recipe here by pull request.

## What is here

`build/get-apps.sh list` prints the current table. At the time of writing: 23 recipes, 19 for the 32-bit port
(18 from releases, WinCDEmu from source) and 23 for ARM64 (all from source).
