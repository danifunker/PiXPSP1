# A first build, from nothing

`build/pixp.sh --platform NAME all` builds a tree that already exists. This page is what has to exist before
it, in the order it is made. **It has not been run from an empty directory**: the port has grown in one build
directory since its first day, and what follows is that directory's history put in order by reading the
scripts. Expect to meet something that is missing here; say so in an issue, or correct this page.

(`build/README.md` is written by `tools/scriptmap.py` and is a table of the scripts; this page is written by
hand and is not overwritten.)

## What the build needs that is not in the repository

- **The source trees** of `build/local.conf.example`: Windows XP SP1 (the tree the port is of), Server 2003 and
  Windows 2000 (what XP's tree lacks), and NT 4.0.
- **The NT 4.0 port this one grew from** (PINT): its NT 3.5 tools and compiler directory, its NT 4.0 tree and the
  `system32` of its built system (`NT35`, `NT40_PRIVATE`, `NT40_PUBLIC`, `PINT_SYSTEM32`). The 32-bit build takes
  its build tools, its run-time libraries and the wireless firmware from there. This is the hardest input to
  come by: without a built PINT tree the 32-bit port cannot be built, and the ARM64 card takes its setup hive
  and its signing directory from the 32-bit tree.
- **The Windows XP SP1 CD** as an ISO, for the data files setup copies and the x86 programs.
- **Checkouts** of Wine, MZ-IME and ReactOS (for DiskPart), and the Server 2003 CD as an ISO, as
  `build/local.conf.example` names them. Mesa, FFmpeg, Box64 and Box86 need none: what the port uses of them is
  in `third_party/`.
- **The container image** `tenox7/msvc-arm32` (Wine with Microsoft C for 32-bit ARM), and the image
  `pixp-clang`, a Dockerfile of two lines quoted at the head of `build/make-arm32lib.sh`.
- **Host programs:** docker, rsync, perl, python3, 7z, mtools, dosfstools, sfdisk, hivexregedit, openssl, zstd,
  coreutils 9.3 or later (`cp --update=none`), `llvm-readobj`, and `rb-cli` (Rusty Backup) for reading and
  writing disk images.
- **A product key** in a file of your own, outside the repository. `build/make-card.sh --strip-key` makes a card
  without it.

## The order

1. `cp build/local.conf.example build/local.conf`, set the paths, then `build/set-trees.sh`: it checks each
   path and makes the links of the build directory every script goes by.
2. `scripts/build/ntroot.sh`: the directory the patches are read against. Then `tools/srccheck.sh`: the trees
   are the ones the patches were made over.
3. The compilers the image does not have: `build/get-msvc-arm64.sh`, `build/get-ucrt-arm64.sh`,
   `build/get-msvc-x86.sh` (ARM64 and its x86 side), and the image `pixp-clang`.
4. The build tree: the first `scripts/build/lib.sh` or `build/pixp.sh ... sync` copies the repository into
   `$PIXP_BUILD/work/RASPI` (32 bits), `work64/RASPI` (ARM64), `work86/RASPI` (x86). `pixp.sh` refuses to start
   without the tree; make its directory first (`mkdir -p $PIXP_BUILD/work64/RASPI/build`) and run the `sync`
   stage.
5. The host tools, which run in the container: `tools/make-tools.sh` (NT's build tools into `obj/host`), then
   `build/make-xpmidl.sh` (XP's MIDL).
6. 32 bits first, because ARM64 reads from it: `build/build-nt.sh` (the NT 4.0 run-time libraries and what of
   PINT the port still uses), `build/make-ksarm.sh` (the offsets of the assembler), `build/make-xpguidlibs.sh`,
   `build/make-xphive.sh` (the setup hive, `SETUPREG.HIV`), `build/make-xpcddata.sh` (the data files of the CD
   and their list), `build/make-xpthemes.sh` (the visual style).
   (The interface and message directories whose headers other components include, `build/xp-first.lst`, need no
   step of their own since 2027-01-02: the `components` stage builds them before the list, twice in a new tree.)
7. `build/pixp.sh --platform arm all`. Its stages are in `build/README.md`; `components` is the long one (a
   day and more for the first run; afterwards the cache keeps what has not changed).
8. For ARM64, after the 32-bit tree stands: `build/make-wow64cpu.sh` and `build/make-wow64x86.sh` (the x86
   processor and the x86 files, with the x86 mirror), `build/make-xpasms.sh` (the side by side assemblies), then
   `build/pixp.sh --platform arm64 all`.
9. `build/make-card.sh --platform NAME --out card.img --strip-key`. Read its notes: what it could not find
   (the bundled programs, the wireless firmware, the x86 files) it leaves off the card and says so, in lines that
   begin "not on the card" and in one line that counts them.

## What `all` does not make

`all` runs `sync gen components wine opengl drivers firmware kernels lists check card verify compare diff`.
Not among them, and read by them: everything of steps 3, 5 and 6, the assemblies, the x86 files and the visual
style. A stage that finds one of these missing says which file it wanted; the script that makes it is in the
list above.
