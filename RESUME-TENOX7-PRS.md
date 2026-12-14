# Resume prompt: review and submit the ARM64 changes to tenox7's repositories

Paste everything below the line into a new Claude Code session (any folder; the paths are absolute).

---

I want the ARM64 changes I made to nine of tenox7's GitHub repositories reviewed, fixed where needed, and
submitted as pull requests to tenox7 from forks under my account, `danifunker`. You have my go to fork, push
to my forks and open the pull requests for the repositories whose review comes out clean; ask me before
anything else that is published or outward-facing (comments on others' issues, closing anything, pushing to
any repository that is not my fork).

## Background

PiXPSP1 is my port of Windows XP SP1 to ARM; its ARM64 port runs on a Raspberry Pi 4 and QEMU `virt`. The
setup card carries programs built for NT 4.0 on ARM (PINT); on 2026-12-14 they were rebuilt natively for XP
on ARM64 (PE32+, AArch64, subsystem 5.01, against XP's own msvcrt.dll) with a kit in PiXPSP1:
`tools/apps64/` (`a64.sh` runs a command with Microsoft C for ARM64 in Docker against the kit on
`/run/media/dani/BigDisk/pixp-apps64/kit`). That work is on PiXPSP1's branch `claude/apps-arm64-0f4db9`
(worktree `/home/dani/repos/PiXPSP1/.claude/worktrees/apps-arm64-0f4db9`); its `APPS64.md` has the status of
every program, the recipes are in its `extras64/`. My own repositories (nt4ports, pixpports) are already
merged and pushed. Nothing has been run on hardware or in an emulator: built, not run.

## The nine repositories

Local clones in `/run/media/dani/BigDisk/pixp-apps64/repos/`, each with a branch `arm64` (one commit each,
two for SDL4NT) on top of tenox7's default branch (`origin`):

| Repo | The change |
|---|---|
| puttyNT | pointer-sized window words (SetWindowLongPtr, GWLP_*, DWLP_MSGRESULT, GCLP_*), fallback macros in `windows/platform.h` for the NT 3.x/4.0 SDKs; its PINT build was checked to still build |
| ntgames | new `arm64.sh`, as `pint.sh` for PINT |
| wintown | `newgame.c`: subclassing with SetWindowLongPtr |
| coolplayer | `stdafx.h` fallbacks; list view / interface state and owner window through *Ptr |
| PINTBALL | DWORD_PTR for MCI/waveOut, INT_PTR dialog procedures, SetWindowLongPtrW; `pintstl.h` float shims skipped on _WIN64 |
| sabreNT | window procedures with WPARAM/LPARAM |
| openttdNT | station window widget swap by assignment (was XOR through a uint32); pointer-size assertion 4 or 8 |
| popNT | `src/stdint.h`: 64-bit intptr_t/uintptr_t |
| SDL4NT | NT 4.0 shims of pointer-sized types only without basetsd.h; 64-bit uintptr_t; Get/SetWindowLongPtr stubs and the non-atomic InterlockedCompareExchange / TryEnterCriticalSection redirections left out on _WIN64 |

`git -C REPO log -p origin/HEAD..arm64` shows each. How each is built for ARM64: the recipe
`/home/dani/repos/PiXPSP1/.claude/worktrees/apps-arm64-0f4db9/extras64/NAME.sh`.

A review was done on 2026-12-14; read its results first: `/run/media/dani/BigDisk/pixp-apps64/pr-review/`
(`SUMMARY.md`, and `REPO.md` per repository with the verdict, findings, a reworded commit message and a
drafted PR title and body). Its outcome:

- Ready: puttyNT, PINTBALL, sabreNT, popNT, SDL4NT (all compile to identical 32-bit objects with the
  PINT 4.0 SDK; nothing else of the 32-bit compilers was available to check).
- Fixed after the review and committed on `arm64` (one more commit each, rebuilt for ARM64): openttdNT (a
  window's 16-byte custom area held a 24-byte struct on 64-bit: buffer overrun; settings offsets; minilzo's
  pointer type), coolplayer (codec cookies holding a pointer as DWORD), puttyNT (`vsnprintf` mapped to
  `_vsnprintf` on ARM64). Re-check these three before submitting.
- wintown: the change is never compiled (it is under OLD_NT, NT 3.x only): do not open a PR; the branch can
  be dropped.
- ntgames: `arm64.sh` depends on PiXPSP1's private kit: do not open a PR until there is a way tenox7 can
  build it (ask me).
- The commit messages name "PiXPSP1's tools/apps64 kit", which tenox7 cannot see: use the reworded
  messages from `REPO.md` (rewrite the branch before pushing it to the fork).
- Open the SDL4NT PR before popNT's and reference it (popNT needs both).
- Separately, popNT has an existing bug on every CPU (`midi.c:259,463` calls `log2f` without a prototype):
  propose it to me as its own small PR, don't fold it in.
- The PR bodies say "not run yet": that is true, so keep it unless I tell you a program was run.

## What to do

1. Review each `arm64` branch: is the 64-bit change correct and complete (pointer truncations the compiler
   does not flag, struct layouts shared with Windows, saved files); can it change the existing builds (NT
   3.1/3.5/4.0 SDKs, Visual C++ 4.x/6, the PINT SDKs) — fallbacks only where those SDKs lack the names;
   does it match the repository's style, commit messages and README conventions (read its history).
2. Fix what needs fixing on the `arm64` branch (new commits, messages ending with the co-author line), and
   check both builds in copies of the tree under `/run/media/dani/BigDisk/pixp-apps64/scratch/`, never in
   the clones themselves:
   - ARM64: as the recipe does, with `.../apps-arm64-0f4db9/tools/apps64/a64.sh 'COMMAND'` run from the
     copy; check the image with `perl .../tools/apps64/pever.pl -check FILE.exe`.
   - 32-bit ARM (PINT): `sh /run/media/dani/BigDisk/nt4work/roytam/sdk.sh DIR 'nmake ...'` (a bubblewrap copy
     of tenox7/pint40sdk; it lacks stdint.h, so PINTBALL cannot be checked there even unchanged — say so).
   Where a repository's README documents builds per CPU, add a short ARM64 note in its style (built with
   PiXPSP1's kit; PiXPSP1 is private, so name it without linking).
3. For each repository that is ready: `gh repo fork tenox7/REPO --clone=false` (under danifunker), push the
   `arm64` branch to the fork, and open a pull request against tenox7's default branch with the drafted
   title and body (in tenox7's style, what changed and why, how it was built, "built, not run"; no
   PiXPSP1 link). One PR per repository.
4. Report: a table of the nine with the PR link or the reason one was not opened, and what was verified
   (which builds) and what was not.

## Rules

- Never run make-xplib, a64lib.sh or any kernel or card build, and never write under
  `/home/dani/pixp-build/work` or `/home/dani/pixp-build/work64`: another session builds there.
- No emulators (at most two may run on the machine and another session uses them). One build at a time.
- No Python for new tooling; `rm` only with literal absolute paths; `bash -n` any script you edit.
- Never read or print `/home/dani/pixp-build/productkey.txt`, any `winnt.sif` or `$winnt$.inf`.
- Don't change PiXPSP1's main checkout; if a recipe in the worktree needs to follow a change (for example,
  to fetch from the fork or from tenox7 once merged), commit it on `claude/apps-arm64-0f4db9`.
