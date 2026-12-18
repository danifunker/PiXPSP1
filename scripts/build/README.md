# scripts/build

Building the port: the patch cycle, one component or a list of them, the kernel, and the lists that say what to build next. All of them work on a build mirror (`work64/` for ARM64, `work/` for 32-bit ARM, `work86/` for the x86 side of WOW64) made by `build/` at the top of the repository.

Every shell script sources `scripts/common.sh` for its paths (`$PIXP_BUILD`, `$PIXP_LOGS`, ...) and names its
usage in its first comment lines.

| Script | What it does | Why it was written |
|---|---|---|
| `cdget.sh` | Extracts x86 files of the XP CD by name, optionally with everything they import. | The x86 side of WOW64 uses the CD's own DLLs; needed to look at or stage them. |
| `closure.sh` | Builds components together with the components their logs show they still need. | Bringing up a component whose libraries were not built yet, without working out the order by hand. |
| `closure2.pl` | Lists the components of the component list that the given targets need, by their `sources` files. | The static form of closure.sh, to plan a build before running it. |
| `depcheck.sh` | Follows the DLLs an image imports (delay-loaded too) and reports those a disk list lacks. | An image with a missing import crashes at load; checked before a card is made. |
| `kernel.sh` | Builds the named kernel libraries (or all of them with `mp`) and links the ARM64 kernel, uniprocessor or multiprocessor. | The kernel is linked from two dozen libraries; replaces kernel.sh and kernelmp.sh. |
| `lib.sh` | Syncs the repository to a build mirror (arm64, arm or x86) and builds one component; one result line and the first compiler errors; the log in the logs directory. | Every change is tried with a build of one component; replaces three near-identical copies (a64lib, a32lib, x86lib). |
| `nd.sh` | Makes a patched file editable from its `.ntdiff` (`begin`), writes the patch back (`end`), makes a new patch over tree files (`new`), updates every stale patch (`sync`). | The repository holds only patches against the source trees; this is the edit cycle for every changed tree file. |
| `needs.pl` | Lists the components that would make the libraries the builds of a list still lack. | Finding what to build next during the first ARM64 pass over the tree. |
| `ntroot.sh` | Makes the directory of links to the reference source trees that the patches are read against, from `build/local.conf`. | That directory existed only by hand on one machine; without it no patch can be opened. |
| `ov.sh` | The same cycle by a path of the XP tree: copies the tree file to `ported/` for a new overlay, or opens its existing patch. | Starting a new overlay by hand (copy, chmod, `nd.sh new`) was three steps that were easy to get wrong. |
| `parity.sh` | Compares the images the 32-bit build has with those of the ARM64 build: missing or unresolved ones. | ARM64 is to match the 32-bit port; this is the measure. |
| `pass0.pl` | Lists the directories whose generated headers and stubs the components of a list include. | A header edit removes generated headers; this names what must run its first pass again. |
| `rellibs.pl` | Lists the components whose library another component names by a relative path. | Such libraries are found only if built first; needed to order the build lists. |
| `restamp.sh` | Gives every image of the ARM64 mirror the subsystem version and debug record its build should have set. | Images built before the linker options were right loaded with the wrong subsystem version. |
| `runlist.sh` | Builds each component of a list with `lib.sh`, one summary line each into a result file. | Rebuilding dozens of components after a header or library change, unattended. |

See also: [`build/porting`](porting/README.md).
