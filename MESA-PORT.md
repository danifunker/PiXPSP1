# Hardware OpenGL: Mesa on the VideoCore (branch `mesa-opengl`)

The user, 2026-11-30: "I want to go for Mesa version. Can you cut a new branch for this work and start on
it?" This file is the plan and the log of that work. Software OpenGL (XP's own generic renderer) is on
`main` and works; this adds a hardware driver beside it.

## What XP expects

`opengl32.dll` asks the display driver for the name of an **installable client driver** (ICD) and, when
there is one, hands every call to that DLL (`DrvCreateContext`, `DrvSetPixelFormat`, `DrvSwapBuffers`, ...).
Mesa's Windows front end (`src/gallium/frontends/wgl`) exports exactly those entry points.

## The pieces

| # | Piece | Source | State |
|---|---|---|---|
| 1 | Power and identify the 3D core | this tree: `arcfw/arm/mailbox.c` (`MailboxProbeV3d`), `probe_v3d=1` of config.txt | written; in QEMU it reports "the domain is not on" (QEMU has no 3D core) and reads no register. **To be run on a board.** |
| 2 | Kernel driver `bcmv3d.sys`: registers, interrupt, GPU memory (buffer objects in memory the GPU can address: contiguous, below 1 GB, bus addresses), job submission (binner and render control lists), and the validation of what user mode hands in (the VideoCore IV has no MMU of its own) | Linux `drivers/gpu/drm/vc4` (vc4_v3d.c, vc4_gem.c, vc4_bo.c, vc4_irq.c, vc4_validate*.c, vc4_render_cl.c) as the reference | not started |
| 3 | Mesa in user mode: the GL state tracker, the GLSL compiler and NIR, the `vc4` Gallium driver (44 sources, 22,700 lines) | Mesa 24.0.9 | not started |
| 4 | The window system glue of Mesa: its `winsys/vc4/drm` speaks Linux DRM ioctls (`include/drm-uapi/vc4_drm.h`); here the same requests as IOCTLs of bcmv3d.sys | to be written | not started |
| 5 | The ICD: Mesa's `wgl` front end as a DLL, named to opengl32.dll by the display driver (an escape of framebuf.dll / bcmvideo) | Mesa `frontends/wgl`, `targets/wgl` | not started |
| 6 | Getting a finished frame onto the screen: first a copy from the GPU's buffer into the window (correct with every window arrangement); later, full screen, the buffer shown by the display pipeline itself | to be written | not started |

Pi 4 and 5 (VideoCore VI/VII) are a second driver pair, Linux `drm/v3d` and Mesa `v3d`, after the first
works. The boards to start on are the Pi 2/3 class, which the port is tested on.

## Facts established (2026-11-30)

- The compiler of the build is Microsoft C/C++ 19.44 for ARM: C11/C17 and C++17/20, enough for Mesa. The
  question is the run-time: Mesa must link against msvcrt.dll of XP (as FFmpeg does here, with the
  compiler's headers and a few compatibility routines) or carry a static run-time whose imports XP has.
- Power: mailbox property tag SET_DOMAIN_STATE 0x00038030 (GET 0x00030030), domain 10 (V3D).
- Registers: 0xC00000 into the peripherals (0x3FC00000 on BCM2836/7), interrupt 10 of the GPU's. `V3D_IDENT0`
  (offset 0) must read 0x02443356 ("V3D", 2).
- Mesa 24.0.9 has the `wgl` front end with the ICD entry points and a `libgl-gdi` target; its `vc4` driver
  has only a Linux DRM winsys.
- Mesa generates part of its sources with Python (Mako templates) under Meson. The host has neither Meson
  nor Mako.

## First compile of Mesa with the compiler of the port (2026-11-30)

The sources of `compile_commands.json` that belong to the core, the compilers, the Gallium helpers and the
vc4 driver (803, tests and Linux-only parts left out), compiled with Microsoft C 19.44 for ARM against the
compiler's own headers, Windows defines, `_WIN32_WINNT` 0x0501: **738 compile as they are, 65 do not.**
Of the 65: 43 are the vc4 driver (its Linux DRM header `xf86drm.h`, and one syntax the compiler does not
take), the rest small (the glapi wrapper built without its option, getopt and expat in tools, `__uint128_t`
in two files, arithmetic on `void *` in two). Nothing was linked: what the objects import from the
run-time, and which of it XP has, is the next question. The experiment is not a build script yet
(the lists are pixp-build/mesa-gen/try.lst and try/).

## Mesa's generated sources (decided 2026-11-30: "Yes one-off then port the script into perl")

`tools/mesa-gen.sh` ran Mesa's own configuration and generators once, in a container that is thrown away: 79
generated sources in pixp-build/mesa-gen/build, and `compile_commands.json`, the 893 sources that
configuration (vc4 and the software drivers, no window system) compiles, with their options. **To port to
Perl**: the 69 scripts of `third_party/mesa/GENERATORS.lst`, 29,500 lines of Python without the modules they
import and their Mako templates. A port is right when it writes the same bytes as the script wrote. It is
large, and it does not hold up the driver: until it is done the generated files are vendored as they were
written, with this record of how.

## Decision needed from the user

1. **Licences.** Mesa is MIT. The Linux kernel driver is GPL 2 (parts of vc4 carry an MIT notice); a driver
   written from it is a derived work unless written from the register documentation alone. To be decided
   before piece 2 is written.

## Test on a board (piece 1)

Add `probe_v3d=1` to config.txt of a card with this firmware. Under the boot menu a line appears:
`V3D: ident 02443356 ........ ........ (the 3D core answers)` is the result hoped for; anything else is
reported as it is. Without the line in config.txt nothing is probed.

## Reference sources (not in the repository)

`pixp-src/mesa/mesa-24.0.9` (archive.mesa3d.org, sha256 51aa686c...582ca4c), `pixp-src/linux-vc4` (files of
raspberrypi/linux, branch rpi-6.6.y: drm/vc4, drm/v3d, raspberrypi-power.c, the uapi headers).
