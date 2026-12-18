# clanker/docs

Working knowledge of the port that was kept outside the repository until 2026-12-17: the notes an assistant
(Claude) wrote for itself while doing the work, gathered by subject. They complement the documents at the top
of the repository (`README.md`, `GAPS.md`, `PLAN-ARM64.md`, `ARM64.md`, `APPS64.md`), which are the project's
own record.

| Document | What is in it |
|---|---|
| [`plan.md`](plan.md) | the high-level plan: what the port is, what "done" means, the order of work, what is open |
| [`design-decisions.md`](design-decisions.md) | the choices that shape the port, each with its reason: ARM64 targets, x86 programs, side by side, Direct3D, driver signing, audio, Wi-Fi, the serial console |
| [`sources-and-scope.md`](sources-and-scope.md) | where code comes from when XP's tree lacks it, in what order other sources are tried, what is left out |
| [`build-notes.md`](build-notes.md) | traps of the build tree and its tooling, the C++ exception flag, the patches-only rule |
| [`debugging.md`](debugging.md) | debugging the kernel and user mode through the emulator; facts of an installed system; test mistakes that cost time |
| [`components.md`](components.md) | where Remote Desktop and a few other larger pieces stood when last recorded |

What is not here, on purpose: anything about the machine the port is built on, credentials and keys of any
kind, and the owner's working arrangements with the assistant. The notes are otherwise as written, so they
carry dates, mention scripts by the names they had then (the kept ones are now under `scripts/`, see
`scripts/MANIFEST.tsv` for old and new names), and sometimes describe a state that later work changed.
