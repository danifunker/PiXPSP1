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

**The first hardware target is the Pi 4** (the user, 2026-11-30: "Switch the target to pi4 for now"; it is the board
at hand until 2026-12-05): VideoCore VI, V3D 4.2, the driver pair Linux `drm/v3d` and Mesa `v3d` (OpenGL 3.1;
the core has its own MMU, so the kernel driver needs none of vc4's validation of shaders and control
lists). The Pi 2/3 class (VideoCore IV: Linux `drm/vc4`, Mesa `vc4`) follows; the table above names its
files, and pieces 3 to 6 are shared but for the Gallium driver.

## Facts established (2026-11-30)

- The compiler of the build is Microsoft C/C++ 19.44 for ARM: C11/C17 and C++17/20, enough for Mesa. The
  question is the run-time: Mesa must link against msvcrt.dll of XP (as FFmpeg does here, with the
  compiler's headers and a few compatibility routines) or carry a static run-time whose imports XP has.
- Power: mailbox property tag SET_DOMAIN_STATE 0x00038030 (GET 0x00030030), domain 10 (V3D).
- Registers: 0xC00000 into the peripherals (0x3FC00000 on BCM2836/7), interrupt 10 of the GPU's. `V3D_IDENT0`
  (offset 0) must read 0x02443356 ("V3D", 2).
- Pi 4: the hub of the core at 0xC00000 into the peripherals (0xFEC00000), core 0 at 0xC04000, interrupt GIC SPI
  74; `V3D_HUB_IDENT1` (hub + 0xC) holds the version (4.2: its low byte 0x24); the clock is the firmware's
  clock 5. Linux powers it through the PM block (GRAFX_V3D, with a reset and the ASB bridge); the probe asks
  the firmware for the domain as on the older boards, which is **an assumption until a board has answered**.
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

## First link: what Mesa needs of the run-time on XP (2026-11-30)

The core, the compilers, softpipe and the `wgl` front end (770 sources; all but two compile, one of them for
a Vista structure, `DrvPresentBuffers`, which wants a guard) linked as a DLL against the libraries of the
XP build (msvcrt, kernel32, user32, gdi32, advapi32, ntdll). Unresolved, apart from parts of Mesa the
experiment had left out:

- **kernel32 of Vista and later**: SRW locks, condition variables, `InitOnceExecuteOnce`, `GetThreadId`,
  `GetCurrentProcessorNumber`; `WaitOnAddress`/`WakeByAddress*` (Windows 8), which Mesa leaves out itself
  with `WINDOWS_NO_FUTEX`.
- **C99 mathematics msvcrt.dll of XP lacks**: copysign, exp2f, fma, fmax, fmin, lrint, llrint, lround, log2,
  rint, round, trunc and their float forms, and the classification helpers of the new headers (`_dclass`,
  `_fdclass`, `_dtest`, `_fdtest`).
- **C library**: snprintf, vsnprintf, strtof, strtoll, strtoull, strnlen, strtok_s, llabs, `__acrt_iob_func`,
  `_fstat64i32`, `_invoke_watson`, `_set_abort_behavior`; the names without underscore (access, fileno,
  getpid, isatty, strdup, stricmp, unlink); `_Mtx_lock`/`_Mtx_unlock` of the C++ library (std::mutex).

Some sixty routines: a compatibility library beside Mesa, as FFmpeg has here (`lavc/mpgcompat.c`), not a
change of run-time. **Nothing seen that stops Mesa in user mode on XP.** Next: the experiment made a build
script (`build/make-mesalib.sh`) with that library, the ICD linked whole, and loaded by opengl32.dll in
the emulator.

## Mesa runs as the ICD of XP, in software (2026-11-30)

`build/make-mesalib.sh` builds **pixpgl.dll** (791 sources of Mesa 24.0.9 by the lists of `third_party/mesa`,
`tools/mesa-lists.pl`; one file of Mesa changed, in `third_party/mesa/overlay`; the compatibility routines of
`ported\multimedia\opengl\mesa\compat`), nothing unresolved against the libraries of the XP build. In the
emulator `glinfo` (ported\sdktools\glinfo) shows the display driver naming "pixpgl", 120 pixel formats of the
client driver, a context whose version string is Mesa 24.0.9, and its triangle on the screen. What it took
beyond the build:

- **Thread local storage for a DLL loaded while the process runs** (`base\ntdll` ldrinit.c, ldrapi.c): XP
  gives it to the images a process starts with only, and Mesa keeps its current context in such storage;
  the load ended with an access violation in DllMain. The loader of the port now allocates every thread's
  vector with 16 spare entries and gives a DLL loaded later the next one, its block allocated for every
  thread of the process (Vista's loader does the same by other means). A change for every process: the
  system starts and runs with it in the emulator.
- The DLL's entry is `_DllMainCRTStartup` of msvcrt.lib (the C++ initializers).
- framebuf.dll answers the OPENGL_GETINFO escape with the name "pixpgl"; opengl32.dll then reads
  `HKLM\Software\Microsoft\Windows NT\CurrentVersion\OpenGLDrivers\pixpgl` (DLL, Version 2, DriverVersion 1,
  Flags 1: all four, or it stays with its generic implementation, as it does with no key). **Setup does
  not write that key yet**: put there by hand for the test.

**Run 61 (emulator, 2026-11-30, the card of this branch, card76-mesa): installs in 35 minutes, the first
installation on the loader with thread local storage for DLLs loaded later.** On it, nothing set by hand:
`irrtest opengl` reports "softpipe: Mesa", OpenGL 3.3, GLSL 3.3 and draws its lit, textured cube and sphere
right, at **3.7 frames a second** where the generic implementation of opengl32.dll made 37: softpipe is
Mesa's reference rasterizer. That is the price of Mesa as the default until a hardware driver draws.

Not done: the games on it; the hardware driver (v3d for the Pi 4), whose kernel half is not started.

## The Pi 4 driver of Mesa, first compile (2026-11-30)

The user: "Let's go for the modern shaders with the hardware drivers": Mesa is the OpenGL of the port (setup
installs pixpgl.dll and writes its OpenGLDrivers key: `layout.inx`, `hivesft.inx`), the hardware driver the
goal. `tools/mesa-gen.sh` now configures v3d too. Of the 49 sources of `gallium/drivers/v3d` and
`src/broadcom` (the shader compiler for the QPUs, the control list packing; nine of them are compiled once
for each core version, 4.2 of the Pi 4 and 7.1 of the Pi 5), **26 compile as they are**; 16 want `xf86drm.h`
(libdrm: the ioctls to the kernel driver, which here become requests to bcmv3d.sys), 2 `sys/ioccom.h`
(the same), one expat (the decoder of control lists for debugging), and four have constructs the compiler
does not take (a variable length array, arithmetic on `void *`, an initializer).

**What Mesa's v3d asks of the kernel driver** (its calls of libdrm, all of them; the structures are those of
`include/drm-uapi/v3d_drm.h`, which bcmv3d.sys takes as they are, as device control requests):

| Request | What the driver does |
|---|---|
| GET_PARAM | the identification registers and what the driver supports |
| CREATE_BO, GEM_CLOSE | a buffer object: pages, and their place in the address space of the core (its MMU) |
| MMAP_BO | the buffer mapped into the process |
| GET_BO_OFFSET | its address as the core sees it |
| SUBMIT_CL | a frame: the binner and render control lists, queued, run, an interrupt at the end of each |
| SUBMIT_TFU | a job of the texture formatting unit (mipmaps, copies) |
| SUBMIT_CSD | a compute shader job (can wait) |
| WAIT_BO, and the sync objects (create, destroy, wait) | waiting for the jobs that use a buffer, or for one job |
| PERFMON_*, the PRIME and FLINK calls | performance counters; sharing buffers between processes: not needed at first |

## The kernel driver, first step (2026-11-30)

`drivers\bcmv3d` (bcmv3d.sys, GPL 2, from Linux `drm/v3d`): the driver loads and makes `\Device\BcmV3d`; at
`IOCTL_BCMV3D_GET_INFO` (and not before: a load never touches the core) it finds the board (the audio node
of the firmware's configuration tree carries the peripheral base and the BCM2711 flag), asks the VideoCore
for the power domain and the clock of the core, maps the hub and core 0 and reads their identification.
`v3dinfo.exe` (ported\sdktools\v3dinfo) makes the request and prints the answer. Setup installs both and
the service (hivesys.inx, layout.inx). In the emulator (a Pi 3 model): the service starts, v3dinfo says
"status 7: not a BCM2711" with the right board revision and peripheral base. **On a Pi 4: not run.**

To try it on an installation that has no bcmv3d yet: copy bcmv3d.sys to system32\drivers and v3dinfo.exe
anywhere, then `sc create bcmv3d type= kernel start= demand binPath= system32\drivers\bcmv3d.sys`,
`net start bcmv3d`, `v3dinfo`. Hoped for: "status 0: the core answers" and "V3D 4.2". If the machine
stops at v3dinfo, the registers were read without power or clock: the firmware does not do for the
Pi 4 what the probe assumes, and the driver must power the core as Linux does (the PM block, the reset,
the ASB bridge).

**The first run on a Pi 4 (the user, 2026-12-01; board revision 00a03115, peripherals at fe000000).** The
firmware took the domain request, reported the domain on and set the clock to 500 MHz, and every register
of the hub and of core 0 read 0xdeadbeef, which is what the bus gives for a block that is held: the
firmware's domain alone does not bring the core out. (The driver called that "status 0": it now takes
0xdeadbeef for no answer, status 10.) The second step, built and sent the same day, **works on the Pi 4** (below): as
`bcm2835_asb_power_on` of Linux does on the BCM2711, the reset of the core is released (PM_V3DRSTN in
PM_GRAFX, the PM block at +0x100000, password 0x5a000000) and the master and the slave side of its bridge
opened (the block Linux calls rpivid_asb, at +0xc11000, identification "BRDG"). v3dinfo prints PM_GRAFX
and both sides of the bridge before and after, and the hub's IDENT1 as the firmware left it. The driver
can be stopped now (`net stop bcmv3d`), and asks again at each request until the core answers.

The second run (the user, the same day): **the core answers.** PM_GRAFX 00001000 -> 00001040; the bridge
identifies itself (62726467), both sides 00000007 -> 00000004 (stop request and acknowledge gone), and
the hub's IDENT1, deadbeef before, reads 000e1124 after: hub ident 42554856 000e1124 00000100 00000e00,
core ident 04443356 81001422 40078121, V3D 4.2. So on the Pi 4 the order is: the firmware's domain 10 and
clock 5 (500 MHz), then the reset and the bridge by the driver. Next: the core's MMU and buffer objects,
the interrupt (GIC SPI 74), the job queue.

Next in the driver: buffer objects and the MMU of the core, the interrupt, the queue of jobs.

## Mesa's generated sources (decided 2026-11-30: "Yes one-off then port the script into perl")

`tools/mesa-gen.sh` ran Mesa's own configuration and generators once, in a container that is thrown away: 79
generated sources in pixp-build/mesa-gen/build, and `compile_commands.json`, the 893 sources that
configuration (vc4 and the software drivers, no window system) compiles, with their options. **To port to
Perl**: the 69 scripts of `third_party/mesa/GENERATORS.lst`, 29,500 lines of Python without the modules they
import and their Mako templates. A port is right when it writes the same bytes as the script wrote. It is
large, and it does not hold up the driver: until it is done the generated files are vendored as they were
written, with this record of how.

## Licence of the kernel driver (decided 2026-11-30: "Let's take gpl")

`bcmv3d.sys` is written from the Linux vc4 driver and is GPL 2, a binary of its own beside the system; Mesa
is MIT.

## Order of work (the user cannot run anything on a board until the evening of 2026-11-30)

What the emulator can prove comes first: **Mesa as an ICD with its software driver (softpipe)** on XP. That
exercises everything of pieces 3 and 5 but the vc4 back end: the run-time question, the state tracker, the
`wgl` front end, opengl32.dll finding and loading the ICD. The kernel driver and vc4 follow, on boards.

## Test on a board (piece 1)

Add `probe_v3d=1` to config.txt of a card with this firmware. Under the boot menu a line appears. On a Pi 4:
`V3D hub: ident ........ ........, core 0 ........: version 4.2 (the 3D core answers)` is the result hoped
for; on a Pi 2 or 3, `V3D: ident 02443356 ........ ........ (the 3D core answers)`. Anything else is
reported as it is: `not probed (1 ...)` the firmware refused the power or clock request, `(3 ...)` it does
not report the domain as on. If the menu never appears with the line in config.txt, the read of the
registers did not return (the core had no power or clock after all): take the line out again. Without the
line nothing is probed. Not run in the emulator for the Pi 4 (the rig there is set up for the Pi 3 models;
on those it reports 3 and reads nothing).

## Reference sources (not in the repository)

`pixp-src/mesa/mesa-24.0.9` (archive.mesa3d.org, sha256 51aa686c...582ca4c), `pixp-src/linux-vc4` (files of
raspberrypi/linux, branch rpi-6.6.y: drm/vc4, drm/v3d, raspberrypi-power.c, the uapi headers).

**The first job (2026-12-01, built, not run on a Pi 4 yet).** `IOCTL_BCMV3D_SELF_TEST` (`v3dinfo test`):
the page table of the core's memory management unit (4 MB, contiguous, not cached, below 1 GB; a scratch
page for illegal addresses), the unit enabled as `v3d_mmu_set_page_table` does, two pages entered, and the
texture formatting unit asked to make a 16 by 16 RGBA8 texture in linear tile order of a raster picture
(`v3d_tfu_job_run`; ICFG raster and texture type 4, IOA format 3). The interrupts of the hub stay masked
and the end of the job is polled in V3D_HUB_INT_STS; the texture is compared with the picture pixel by
pixel. v3dinfo prints MMU_CTL, the violation address, TFU_CS before and after, INT_STS, the wait and the
count of wrong pixels. On the emulated Pi 3 the driver loads, answers status 7, stops and loads again.

**The first job on the Pi 4 (the user, 2026-12-01): it ran.** TFU_CS 00002000 -> 00012000 (one
conversion counted), V3D_HUB_INT_STS 00000002 (the unit's completion) at the first poll, MMU_CTL
060d0c01 with no error bit and no violation address: the page table, the two entries and the unit work.
All 256 pixels of the texture were written and 128 were not where the test looked: the test's picture
was wrong, not the core. Linear tile order is only for pictures one micro tile wide or high
(`v3d_get_lt_pixel_offset` of Mesa asserts it), and 16 by 16 is neither. The test is now 16 by 4
(test5, sent, not run yet). (The first v3dinfo closed its handle before the request: error 6.)

**Test5 on the Pi 4 (the user, 2026-12-01): PASSED.** 16 by 4, 0 of 64 pixels wrong, all 64 written;
TFU_CS 00012000 -> 00022000, INT_STS 00000002, MMU_CTL 060d0c01, no violation. The power sequence, the
page table and a job through the texture formatting unit are proven on the board. Next in bcmv3d.sys:
buffer objects (CREATE_BO, MMAP_BO, GET_BO_OFFSET, GEM_CLOSE, GET_PARAM), the interrupt (GIC SPI 74)
in place of polling, the job queue (SUBMIT_CL, SUBMIT_TFU, WAIT_BO); in pixpgl.dll Mesa's v3d driver
with the shim for its kernel requests.

**Buffer objects, the interrupt, jobs by handle (2026-12-01; built, not run on a Pi 4 yet).** In
bcmv3d.sys, with Mesa's structures as they are (function 0x810 + the DRM number of the request, 0x81F
for the closing of a buffer): CREATE_BO (pages of the system by MmAllocatePagesForMdl, a run of the
core's addresses on 128 KB, the page table entries), MMAP_BO (the buffer in the caller's address space,
not cached; the address comes back in `offset`), GET_BO_OFFSET, GEM_CLOSE, GET_PARAM (the
identification, the texture unit there; compute, cache flush, performance monitors and multisync not),
SUBMIT_TFU by handles, WAIT_BO (a job is over when its request returns). The buffers of an open of the
device go when it is closed (IRP_MJ_CLEANUP). The interrupt of the core (interrupt ID 106 of the GIC,
level 3) is connected at the first request; the end of a job comes by it, and by a look at the unit
should it not come in half a second. `v3dinfo test` does the kernel's own test and then this path from
user mode, and prints how each job ended. On the emulated Pi 3 the driver loads, answers, stops and
loads again. Not there yet: SUBMIT_CL (binning and rendering), synchronisation objects, a queue (one
job at a time under the lock of the device).

**Test6 on the Pi 4 (the user, 2026-12-01): PASSED.** Buffers of the program at core addresses
00020000 and 00040000, mapped at 00340000 and 00350000, the job by their handles: 0 of 64 pixels wrong.
`interrupt connected 1, interrupts 1; jobs 1: 1 ended by interrupt, 0 by polling`: interrupt ID 106,
level 3, level sensitive is right for the core on the BCM2711.

**Binning and rendering (2026-12-01, test7; built, not run on a Pi 4 yet).** `IOCTL_BCMV3D_SUBMIT_CL`
with Mesa's `drm_v3d_submit_cl`: the handles are read from the caller (probed) and must be its own;
the overflow memory of an earlier job is cleared (V3D_PTB_BPOS), the caches invalidated (L2TCACTL
flush, SLCACTL all four), CT0QMA/QMS and CT0QTS set when given, and the binning list started by
CT0QBA/CT0QEA; after FLDONE the rendering list by CT1QBA/CT1QEA, until FRDONE. The interrupts of core 0
(FRDONE, FLDONE, OUTOMEM, GMPV) are open while a frame runs; the wait wakes on them and looks at the
status registers itself every 20 ms, so a frame ends without the interrupt too. OUTOMEM gives the
binner another 256 KB buffer (v3d_overflow_mem_work), freed when the frame is over. An error of the
memory management unit is counted, its MMU_CTL and violation address kept, and cleared. A list that
has not moved (CTnCA, CTnRA) for half a second, or a frame of more than 30 s, is given up: where the
lists stood is kept for GET_STATS and the core reset (the bridge shut, PM_V3DRSTN taken and released,
the bridge opened, the memory unit set up again with the same page table; bcm2835_reset_reset). The
reset path has not run anywhere. The frame is over when the request returns, so the synchronisation
objects of the request need nothing of the driver: the shim in pixpgl.dll can hold them as always
signalled. `v3dinfo test` now ends with two frames: 128 by 128, no primitive, cleared to a colour and
stored as RGBA8 in raster order, the lists written by hand (`v3dframe.h`) in the order Mesa writes
them for such a frame. `tools/v3dframe-check.c`, on the build machine, makes the same lists with
Mesa's generated packers: 0 bytes differ.

**Test7 on the Pi 4 (the user, 2026-12-01): PASSED.** Two frames, each 0 of 16384 pixels wrong and all
written; binning lists 2, rendering lists 2, no overflow, no reset, no error of the memory unit; status
00010002 (FLDONE, then FRDONE). The interrupt count of the core was 2 for four list ends: a list this
small is over before the wait first looks, and the look takes its status. The kernel driver runs
frames; next is Mesa's v3d driver in pixpgl.dll.

## Mesa's v3d driver in pixpgl.dll (2026-12-01; links, not run on a Pi 4 yet)

`tools/mesa-lists.pl` now takes `gallium/drivers/v3d` and `src/broadcom` (cle, common, compiler, qpu):
851 sources. Nine of the driver are compiled once for V3D 4.2 and once for 7.1; a line of SOURCES
`path:V3D_VERSION=42` gives the definition and the object its suffix. All compile and the DLL links
with nothing unresolved (11.5 MB). What it took:

- **`third_party/mesa/pixp-include`**, ahead of every other include directory: `xf86drm.h`,
  `xf86drmMode.h`, `libsync.h`, `err.h`, `sys/ioccom.h`, `sys/mman.h`, `sys/sysinfo.h`. The request
  numbers of drm.h are encoded as Linux encodes them; `drmIoctl`
  (`overlay/src/gallium/winsys/v3d/pixp/pixp_v3d_drm.c`) takes number and size out of them and sends
  the structure to bcmv3d.sys (0x810 + number - 0x40; GEM_CLOSE to 0x81F). `mmap` of the "offset"
  MMAP_BO returns is the address itself. The device is one handle for the process, the "file
  descriptor" a token; fences and synchronisation objects are always signalled.
- **GNU C that Microsoft C does not take**, each changed in a copy in the overlay and marked PiXP:
  the statement expressions of `cl_emit`, `cl_emit_with_prepacked`, `v3dx_pack` (v3d_cl.h),
  `v3d_X`, `V3DV_X` (v3d_context.h) and `QPU_SET_FIELD` (qpu_pack.c), now expressions; two variable
  length arrays (nir_to_vir.c, vir_register_allocate.c); arithmetic on `void *` (v3d_cpu_tiling.h,
  v3d_tiling.c, v3d_cl.c, v3d_job.c, v3d_resource.c, v3dx_state.c); in v3d_screen.c the disk cache
  query outside its `#ifdef` and a screen made with no configuration.
- **make-mesalib.sh compiles a directory that has overlay files from a merged copy** (obj/xp/mesa/
  merged, dates kept): a source finds the headers beside it before any include directory, so a
  changed header was not seen while it lay in the overlay alone.
- **The wgl target** (overlay of targets/wgl/wgl.c): "v3d" is tried first unless
  LIBGL_ALWAYS_SOFTWARE; `pixp_v3d_open` succeeds only when bcmv3d.sys is started and its core
  answers, otherwise softpipe as before. Presenting reads the back buffer through a transfer and
  StretchDIBits it (slow; GAPS.md).
- compat: `asprintf`, `llroundf`.

`glinfo` now announces and reads back each step (clear, triangle, first SwapBuffers); `v3dinfo
stats` prints what bcmv3d.sys counted.

**OpenGL on the 3D core of a Pi 4 (the user, 2026-12-01).** gl-test1: vendor Broadcom, renderer
"V3D 4.2.14", OpenGL 3.1; a fault in glFinish, in RtlpWaitForCriticalSection under
v3d_bo_last_unreference: Mesa never initializes `screen->bo_cache.lock` (a zeroed pthread mutex is
usable, a zeroed critical section is not). Initialized in v3d_screen_create (overlay). gl-test2: the
clear reads back 1a 33 66 ff, the middle of the triangle 6e 48 49 ff (what softpipe gives in the
emulator), SwapBuffers shows it, **229 frames in 5 seconds** in the 332 by 246 window, glGetError 0.
bcmv3d.sys: 936 frames, as many binning and rendering lists, no overflow, no reset, no error of the
memory unit. The user: the first start took "a really long time" until the triangle came up, the
second was almost instant; not looked into (the 11.5 MB DLL read from the card the first time, or
the first compile of the shaders, are the candidates).

**GLSL did not compile at all (found 2026-12-01 with `glinfo more` on softpipe).** Every shader with a
`#version` line failed: "0:1(13): syntax error, unexpected '('". Mesa's preprocessor writes the line
back with `"#version %" PRIiMAX "%s%s"`, PRIiMAX being "lli"; msvcrt.dll of XP knows no "ll" (nor
"j", "z", "t", "hh"), took 32 of the 64 bits and printed the two strings from the wrong place:
"#version 120(null)(null)". `compat/xpprintf.c` now stands in front of the printf family of
msvcrt.dll (_vsnprintf, _vscprintf, vsprintf, vfprintf, vprintf and the variadic ones) and rewrites
those modifiers ("I64", or dropped). After it, in the emulator on softpipe: the program links and
draws 80 80 40. Also: `program/dummy_errors.c` out of the lists (its `_mesa_error_no_memory` was the
one the link kept).

`glinfo more` (glmore.c): depth test, blending, a texture, mipmaps made by the driver, a GLSL 1.20
program, a framebuffer object, 3000 triangles a frame from a vertex buffer; each announced, each
read back. Reference on softpipe in the emulator: ff 00 00 / 80 00 80 / 28 50 c8 / 80 80 40 /
80 80 40 / ff ff 00, 24 frames in 5 s; irrtest opengl 3.8 frames a second.

**`glinfo more` and irrtest on the 3D core of a Pi 4 (the user, 2026-12-01): all right.** Depth
ff 00 00, blending 7f 00 80, texture 28 50 c8, mipmaps 80 80 40, the GLSL program linked and drew
80 80 40, the framebuffer object ff ff 00; 3000 triangles a frame: 240 frames in 5 s (softpipe in
the emulator 24); irrtest opengl **47.7 frames a second** (softpipe 3.8; the generic implementation
of opengl32.dll made 37 in the emulator). Every count is about 48 a second whatever is drawn: the
wgl front end holds SwapBuffers to the refresh rate (swap interval 1, `wait_swap_interval` sleeps),
so these are the limit, not the speed. One message at the end of both: "Failed to submit TFU job:
-1": BCMV3D_SUBMIT_TFU had a pad before `extensions` that Mesa's structure has not (96 bytes
against 88), so the driver refused the request and Mesa made the mipmaps itself. Taken out.

**card80 (2026-12-01): the setup card with all of the above; delta against card76 1.6 MB.** One
installation in the emulator (Pi 3, 40 minutes, to the desktop with no dialog): bcmv3d running
(status 7 there), `glinfo more` on softpipe all right, the adapter at 10.0.2.15, the PiNT and PiXP
groups in the Start menu. `glinfo more` has a second group, GLSL 1.40 (a vertex array object, a
matrix, a loop and a texture in the shaders; integers and bit operations; a uniform block; four
instances; the compiler's words on a wrong shader): on softpipe 28 50 c8 / 22 50 06 / 80 40 20 /
ff 00 00 and "0:2(15): error: `undeclared' undeclared". Not run on a Pi 4 yet (test5), nor the
texture unit jobs of Mesa after the structure was put right.

**card81 (2026-12-01): through an installation in the emulator** (the second of the day, to the desktop
with no dialog): the eleven screen savers in system32 and in the list of Display Properties (the
logon saver the default, its preview drawn), `glinfo more` on softpipe all right, the window read by
GDI shows the triangle, the adapter at 10.0.2.15, bcmv3d running. Deltas: card76-to-card81.zst
(2.0 MB), card80-to-card81.zst (1.2 MB).

**update81 on the Pi 4 (the user, 2026-12-01): all of `glinfo more` right on the core**, the GLSL 1.40
group too (28 50 c8, 22 50 06, 80 40 20, ff 00 00); the texture unit job of Mesa taken (1, ended by
the interrupt). But 3000 triangles a frame with the swap interval at 0: 249 frames in 5 s, the same
50 a second as everything else, so it was never the refresh: a frame shown is read back from a buffer
mapped around the cache (MmNonCached), about 20 ms for 332 by 246. The user: 3D Pipes "is having a
really hard time", the other OpenGL savers work; Pipes draws without a back buffer and flushes all
the time, each flush a read of the whole screen.

**The buffers through the data cache (2026-12-01; built, loads in the emulator, not run on a Pi 4).**
MMAP_BO maps MmCached. Around every job (SUBMIT_CL, SUBMIT_TFU) the lines of each buffer of the job
that the calling process has mapped are written back and dropped, by address (DCCIMVAC over the
user mapping, then a barrier): before the job for what the program wrote, after it for what the core
wrote. Right because a job is over when its request returns; costs a pass over every mapped buffer
of the job twice (textures too), which a list of what was written since would cut. GET_STATS counts
the pages; `v3dinfo test` times 25 MB of reads from a buffer.

The firmware's menu waits 10 seconds after an installation, where text setup wrote 20 (bootvar.h,
DEFAULT_TIMEOUT; the user). In the next card; not through an installation.

**The cached buffers on the Pi 4 (the user, 2026-12-01): three times the frames, every picture
right.** The triangle 435 frames in 3 s (147 before), 3000 triangles a frame 766 in 5 s (249
before), all read-back values of `glinfo more` as before; 2439 frames, no reset, no error of the
memory unit, 602448 pages taken out of the caches. (v3d.txt of that run, with the time of the
reads, was not sent.)

**3D Pipes "hanging the system" on the Pi 4 (the user, 2026-12-01), black in the emulator.** The
saver was running, in `SS_DIGITAL_DISSOLVE_CLEAR::CalibrateClear` (sscommon clear.cxx): before its
first pipe it clears the screen in some thousands of small rectangles, glScissor, glClear and glFlush
for each, with no back buffer; and the wgl target read the whole picture back and drew it to the
window at every flush. The v3d driver now keeps for each resource what jobs (their draw rectangle)
and writes have changed of it since it was last shown (`pixp_damage`, v3d_resource.h, v3d_job.c,
v3d_resource.c), and `pixp_v3d_present` shows only that when the window already shows the same
resource (a table of 16 windows); another resource (SwapBuffers) is shown whole as before. Built;
`glinfo more` and `glinfo single` right on softpipe in the emulator (whose path is not this one);
**not run on a Pi 4** (pi4-pipes-test.zip). On softpipe the saver stays as slow as it was.
make-mesalib.sh compiles a source again when a header beside it in a merged directory, or one of
pixp-include, is newer than its object: the objects of v3d had to be removed by hand after the
structure changed.

**card82 (2026-12-01, built, through no installation):** card81 with bcmv3d.sys mapping its buffers
through the cache, pixpgl.dll showing only what changed, and the firmware menu at 10 seconds.
Delta: pixp-build/delta/card76-to-card82.zst. (setupdd.sys has had 17 names unresolved since before
this branch: the cabinet compressors under NT 4.0's fci.lib; unchanged by the timeout.)

**The buffers of a window in raster order (2026-12-02; built, not run on a Pi 4).** v3d made them
tiled like any texture (wgl asks for PIPE_BIND_DISPLAY_TARGET, which v3d did not look at), so each
frame shown was taken out of the tiled order into a buffer made for that frame before GDI copied it
to the window. `v3d_resource.c` of the overlay now makes such a buffer in raster order, and the
transfer of `pixp_v3d_present` is the mapping of the buffer itself: one copy, by GDI. The Direct3D
device (pixpd3d8.dll) shows its frames through the same path now (D3D-GPU-OPTIONS.md).
