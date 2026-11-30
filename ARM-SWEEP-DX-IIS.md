# ARM fall-through sweep, part 2: DirectX and IIS (read-only audit, 2026-11-29)

This uses the same criteria and chain parser (`scratchpad/chains.pl`) as `ARM-SWEEP.md`. It covers what that
report left out: multimedia/directx, windows/core/dxkernel, the DirectX SDK headers in public/sdk/inc,
inetsrv/iis, inetsrv/iis/inc and public/internal/inetsrv.

Method:
- The chain parser was run over 3,883 DX files and 7,133 IIS files. It found 334 DX chains and 132 IIS
  chains that test an architecture and never mention ARM.
- A grep listed every `__asm`/`_asm` file, `*.asm` file, `i386\` directory and `i386_SOURCES`, and every
  `!if` on AMD64/IA64/386 in the SOURCES, sources.inc, *.mk and makefile.inc files.
- Targeted greps looked for: PROCESSOR_ARCHITECTURE, IMAGE_FILE_MACHINE, va_list tricks, pack pragmas,
  Interlocked*64, memory barriers, and "i386"/"x86" strings.
- Every chain in a built directory was read in context, and most of the others were too.
- Each ported/ override in these trees was read. All of them are C++ conformance fixes (`&` on member
  pointers, `typename`, implicit int), except wamxcf.cxx (an ARM stack walk) and osrc/dllmain.cpp (a buffer
  size).

"Built today" means the directory is in build/xp-components.lst. "IIS queue" means it is in
build/xp-iis-queue.lst: it compiles, but per GAPS.md several of those images still have unresolved names
and are not on the card.

General observation (it removes a whole class of worries): MSVC x86 and MSVC ARM lay out structures the same
way. Both align `__int64`/`double` to 8 inside a structure by default, and both are little-endian. So the
wire formats (DirectPlay 8 frames), the on-disk formats (dinput .ffe effect files, the metabase) and the
perf-counter blocks come out identical. The only layout differences are on the stack (64-bit arguments,
varargs), and nothing of that kind was found in the built code here.

---------------------------------------------------------------------------------------------------------

## DirectX (multimedia/directx, windows/core/dxkernel, SDK headers)

### DX-1. DirectMusic software synth: the interleaved (DX6/DX7) mixers never write to the buffer on ARM
- **Where:** multimedia/directx/dmusic/dmsynth/mix.cpp.
  - Mix8: 94-131.
  - Mix8Filter: 1057-1074.
  - Mix16Filter: 1175-1192.
  - Mix16: 1272-1308.
  - The mono variants are under ORG_MONO_MIXER and are not compiled.
- **Construct:**
  ```
  #ifndef _X86_
  #ifdef _ALPHA_
      if( ALPHA_OVERFLOW & (nBitmask = __ADAWI( (short) lLM, &pBuffer[dwI] )) ) ...
  #else // !_ALPHA_
      // TODO -- overflow detection on ia64 (+ axp64?)
  #endif
  #else // _X86_ (dead code)
      pBuffer[dwI] += (short) lLM;  _asm{jno no_oflowl} ...
  ```
  In Mix8Filter and Mix16Filter it is a bare `#ifdef _X86_ pBuffer[dwI] += ...; _asm{jno..} #endif`.
- **What ARM gets:** the voice is interpolated, filtered and volume-scaled, and the result is thrown away.
  The only `pBuffer[...] +=` is inside the x86 or Alpha branch, so every voice rendered through an
  interleaved buffer adds nothing, and the output is silence.
  - Interleaved buffers are what `IDirectMusicSynth::Render` uses. That is the DX6/DX7 port path:
    `IDirectMusic::CreatePort` plus the CDSLink sink, umsynth.cpp:936-948, with `m_dwBufferFlags =
    BUFFERFLAG_INTERLEAVED` (umsynth.cpp:172, 509).
  - The DX8 audiopath path (RenderToBuffers, BUFFERFLAG_MULTIBUFFER, umsynth.cpp:1691) uses MixMulti*.
    Its C branch (mixmulti.cpp:3525-, `#if 1` saturating add at ~3593) is correct.
  - Result: DX8 audiopath music plays, but every DirectMusic app of the DX6/DX7 kind, and MIDI through a
    DirectMusic port, is silent. IA64 had the same bug (the TODO), and it never shipped DirectMusic.
- **Built today:** yes, multimedia/directx/dmusic/dmsynth/daytona (dmsynth.dll).
- **Severity:** feature silently missing (silent output). Confidence: high in the mechanism; needs a test to
  confirm reachability (a DX7-style port playback).
- **Existing override:** ported/.../dmsynth/dslink.cpp and umsynth.cpp. They fix member-pointer syntax
  only.
- **Fix:** in the four `#else`/missing branches, add a saturating add:
  `long s = pBuffer[dwI] + (short)lLM; if (s != (short)s) s = (s > 0) ? 32767 : -32768; pBuffer[dwI] = (short)s;`
  This is the same code mixmulti.cpp uses. The ARM `__qadd16`/SSAT intrinsics are an option.
- **ARM64:** same.

### DX-2. Direct3D 6 ramp device refused on every non-x86
- **Where:**
  - dxg/d3d/dx6/d3dim/d3dcreat.cpp:393-399 (enumeration).
  - dxg/d3d/dx6/d3dim/d3ddev.cpp:962-967 (creation).
- **Construct:**
  `#ifndef _X86_ if (IsEqualIID(riid, IID_IDirect3DRampDevice)) { // quietly fail ... return DDERR_INVALIDPARAMS; } #endif`
- **What ARM gets:** DX3/DX5-era games that ask for the Ramp (8-bit) emulation device get no such device
  and fail. XP x86 offers it.
- **Built today:** yes, dx6/d3d/daytona (d3dim.dll, "ok" in BUILD-STATUS). It is of little use until
  ddraw.dll exists (GAPS: ddhel).
- **Severity:** feature silently missing. Confidence: high in the gate. Unknown whether the ramp rasterizer
  (dx6/rast/rampspan, rampold) has a usable C path: rspnutil.h has C `#else`, rampold.cpp:14-191 has an
  `#else`.
- **Override:** none.
- **Fix:** later, once ddraw works, allow ramp on `_ARM_` if the ramp spans build in C. Otherwise leave it
  and log it in GAPS.
- **ARM64:** same decision.

### DX-3. D3D link SOURCES ask x86-only binary libraries on ARM: `!if !($(AMD64) || $(IA64))`
- **Where:**
  - dxg/d3d/dx7/link/sources.inc:29-34 and 47-50.
  - dxg/d3d/dx6/d3d/sources.inc:29-34 and 49-52.
  - dxg/d3d8/bldlink.inc:35-40.
  - dxg/swrast/rgb/dll/sources:43-46.
  - dxg/swrast/rgb/lib/sources:35-38.
  - dxg/d3d8/gensym/sources.inc:9-11.
- **Construct:**
  ```
  !if !($(AMD64) || $(IA64))
  TARGETLIBS=$(TARGETLIBS) $(D3DDX7)\lib\$(PLAT_DIR)\*\$(KINTELLIB) ... $(X3DLIB)   (ikpsgp700.lib, iwpsgp700.lib, x3d.lib)
  LINKLIBS=$(LINKLIBS) $(D3DDX7)\rast\mmxspan\...\rmmxspan.lib
  ```
- **What ARM gets:** the test means "x86", but ARM satisfies it. So the link asks for:
  - Intel's and AMD's PSGP geometry libraries, which are prebuilt in lib\daytona\i386 only;
  - rmmxspan.lib, whose directory is `mmxspan{x86}` in rast/dirs and is never built for ARM.

  The code that uses them is `#ifdef _X86_` (fe/d3ddev.cpp:60-64, 1516-1539), so ARM does not need them.
  d3dim700.link.err today shows only the ddraw and rast names (AcquireDDThreadLock, GetSwHalProvider ...).
  Either the port's SOURCES reader evaluates the test as false, or it drops missing libraries. That is
  worth checking, so the build does not depend on the luck of a wildcard.
- **Built today:**
  - dx7/link/daytona: yes, with 13 unresolved.
  - dx6/d3d/daytona: yes.
  - d3d8 and swrast: not built yet.
- **Severity:** build blocker for the future build, or latent. Confidence: medium. How srcmacro.sh
  evaluates `!(...)` with undefined macros was not traced.
- **Override:** none.
- **Fix:** in the port's version of these SOURCES, use `!if $(386)`, or `!if !($(AMD64) || $(IA64) ||
  $(ARM))`.
- **ARM64:** same (add ARM64).

### DX-4. Software rasterizer and transform pipeline: x86 assembler that ARM never needs, and the C halves
Most of the D3D "beads", PSGP and MMX code is x86 assembler with a C `#else`, or it is reached only
through an `_X86_` selection, so ARM correctly gets C. This was verified for:
- dx7 rast spaninit/rastcoll.cpp. The MMX monolithic list is only under `_X86_`, and the normal list is
  always searched.
- cspan/cspnutil.h. imul32h and imul32h_s20 have C fallbacks.
- setup/walk.cpp:474. The C walk is used when `!defined(_X86_)`.
- setup/buffer.cpp:438. The FP exception unmask happens only on x86.
- util/d3dflt.h. FTOI, SCALED_FRACTION, FLOOR, CEIL, FLD_BEGIN_DIVIDE and the FLOAT_* compares all have C
  `#else`, and the FPU_* macros become no-ops.
- util/d3dutil.h:103. VecNormalizeFast falls back to pVecNormalize, so i386/math.asm is only an x86
  source.
- inc/d3dfe.hpp:27-64. CD3DFPstate is empty on ARM, which is correct because VFP is IEEE per operation.
- inc/d3di.hpp:1319. The C Cost() equals the x86 asm bit for bit.
- fe/dlld3d.cpp. CPU detection leaves isMMX = FALSE and dwCPUFeatures = 0.
- dx7/tnl. The sources use the C pvvid/pvone/loops generated from .mcp; tnl\i386\*.asm is not in the
  SOURCES.
- dx6 pipeln/rgblt.cpp. The asm lights are under `_USE_ASM_`.

Things still worth noting for the future D3D build (not built yet: dx7 tnl, cspan, setup, d3dif and
spaninit; all of d3d8, ref8, swrast and ref):
- **(a)** FTOI on x86 is fistp under the mode D3D sets. That is chop, set where `FPU_MODE_CHOP_ROUND` is
  used, and round-to-nearest elsewhere (`CD3DFPstate` clears the rounding bits). ARM's `(INT)(f)` always
  truncates. In the code that runs x86 in round-to-nearest, ARM gives a value up to 1 lower for positive
  non-integers (texel and pixel edges).
  - Cosmetic or wrong behaviour; confidence low; needs a pixel-compare test.
  - Fix: if seen, define FTOI as `lrintf` (VCVTR) under `_ARM_`.
  - The same applies to dsound/dsdmo/distort.cpp:170-177 (`fistp` against `(int)`), where the difference
    is half an LSB.
- **(b)** d3d8 PSGP and FP setup (fe/d3ddev.cpp:1005-1164 and 1289-1368, fe/dlld3d.cpp) are all
  `_X86_`. ARM gets the C pipeline. No action.
- **(c)** ref8/inc/rdcomm.hpp:517, ref/inc/rrutil.hpp:259 and ref/rast/refrast.cpp:341-455 have x86 FPU
  setup with C `#else` or no-ops. Fine.
- **ARM64:** same, and see DX-9.

### DX-5. dxdiag reports no processor name and no speed on ARM
- **Where:** multimedia/directx/dxdiag/sysinfo.cpp:420-432, 724-1000 and 1079-1650.
- **Construct:** `if (... SystemInfo.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_INTEL) GetVendorNameAndCaps(...) ... else if (== IA64) "IA64" else if (== MIPS) ...`
  It is followed by `#ifdef _X86_ GetCPUSpeed()`.
- **What ARM gets:** an empty or "unknown" processor string on the System tab and in the saved report. The
  CPU-speed timing is x86-only.
- **Not built yet:** dxdiag is not in the list.
- **Severity:** cosmetic. Confidence: high.
- **Override:** none.
- **Fix:** add `PROCESSOR_ARCHITECTURE_ARM`: "ARM" plus wProcessorLevel/Revision, or take
  `HKLM\HARDWARE\DESCRIPTION\System\CentralProcessor\0\ProcessorNameString`.
- **ARM64:** same.

### DX-6. DirectMusic system clock: Pentium TSC clock x86-only (handled)
- **Where:** dmusic/dmusic/dmsysclk.cpp:64-87, 162-177 and 211-337. ProbeClock falls to
  `SYSCLOCK_WINMM`, which is also the x86 default (`fUsePentium = FALSE` unless a registry value is set).
- **Built today:** yes, dmusic/daytona.
- No action. **ARM64:** same.

### DX-7. DirectSound: inline asm switched by `USE_INLINE_ASM` (handled)
- **Where:** dsound/dsound/dsoundi.h:92-101.
- **Construct:**
  `#if !defined(Not_VxD) && !defined(_X86_) #define _X86_` ... `#if defined(_X86_) && !defined(WIN64) #define USE_INLINE_ASM`
- **Check:** `-DNot_VxD` is in dsound/dsound/sources.inc:25. So ARM does not get a forced `_X86_` (that
  would have been a disaster) and USE_INLINE_ASM stays off. The fallbacks:
  - filter.c FloatToLongRX → `(long)f`;
  - dxcrt.c → pow/log;
  - grsource.cpp MMX probe → m_fUse_MMX stays 0 (NEW zeroes the object, HEAP_ZERO_MEMORY), so the 8-bit
    path uses the C map tables;
  - debug.h → DebugBreak;
  - rtfast.c (asm) is not in SOURCES.
- **Built today:** yes, dsound/daytona.
- **Caution for any port edit:** never drop `-DNot_VxD` from that sources.inc. **ARM64:** same.

### DX-8. DirectInput: x86 asm and IA64 cases (handled for ARM32)
These were checked and are fine on ARM32:
- dical.c:58-76 `CCal_MulDiv` asm. ARM uses MulDiv, which rounds where the asm truncated, so calibration
  can differ by 1 unit. Cosmetic.
- dieff.c:832 `_ftol` and dithunk.c (16-bit thunks) are WIN95 only.
- dieff.c:914 and 1007 atan2(0,0) guard: the RISC branch is safe.
- common.c:970 refcount init.
- assert.c:628 `#error` chain: it is inside the XDEBUG-only Callback_CompareContexts, not in a free build.
- dinputi.h:1239: `#pragma message` only.
- sources.inc `-D_X86_` appears only under `!IFDEF TARGET_WIN95`.
- **Built:** dx7/dll and dx8/dll (dinput.dll, dinput8.dll), diconfig, dimap, pid, gamectrl/default.
- **ARM64:** must take the `_M_IA64` cases:
  - diriff.c:234-529: the `DIEFFECT_FILE32` reader for .ffe files, which hold 32-bit pointers.
  - dinputi.h:305: InterlockedExchange64 for pointers.
  - dimem.c:121.

  Change those tests to `_WIN64`.

### DX-9. ARM64-only notes in DirectX (ARM32 takes the right side)
- dd/ddraw/main/ddiunk.c:651-686: `#ifndef _IA64_` (WOW64 check) `#else "Pre-DX8 D3D interfaces are not
  supported on IA64" return E_NOINTERFACE`. ARM32 gets pre-DX8 D3D, which is correct. ARM64 needs a
  decision. AMD64 takes the non-IA64 side.
- dplay/dnet/common/osind.cpp:323 and 1332-1442, plus many dinput/d3d8 `ifdef _IA64_` around `%p`/`%08x`:
  debug strings only.
- dmusic/shared/toolprops_i.h and public/sdk/inc/dxtmsft3guid.h: MIDL IID files split on
  `_M_IA64||_M_AMD64`. ARM64 needs the 64-bit half.

### DX-10. Kernel side (dxg.sys, dxapi.sys, dxgthk.sys): handled
- windows/core/dxkernel/dxg/dxg.cxx:27-29 and 254-259, ddkcomp.h:55-64: x86 keeps a private copy of
  MmUserProbeAddress. ARM uses MM_USER_PROBE_ADDRESS from ntosp/ntddk, which is correct.
- dxapi/dxapi.src: the `#else` export list (undecorated) is right for ARM.
- dxgthk.def: forwarders only.
- **Built today:** yes, all three. **ARM64:** same.

### DX-11. Not built yet; NT-irrelevant (Win9x / 16-bit / VxD)
These need no ARM work. For the checklist:
- dd/ddraw/ddraw16, ddhelp/win9x, ddraw/main ddgdi32.c, `WIN95` asm blocks in ddsblt.c, ddsacc.c,
  alphablt.c and ddraw.c (`NT_FIX` is not defined), and ddrawex/dx3inc.
- dsound/dsvxd, dmusic/dmusic16, dmusic32, dplay/dplay/vxd, dplay/dplay/serial/win9x, dinput dithunk.c
  (WIN95), dxcrt (`!if $(386)` only).
- dmsynth float.cpp and miniport.cpp are only for `DMSYNTH_MINIPORT`, which no SOURCES builds. float.cpp
  is x87 save/restore asm under `#ifndef _ALPHA_` and would need a C version if a kernel synth is ever
  built.
- dmsynth mmx.cpp is `i386_SOURCES` only.

### DX-12. Others checked, fine
- **ddrawex crtfree.h:** intrinsics. Built.
- **dxg/misc/memalloc.c:70:** `_ReturnAddress()` on non-x86.
- **dxvb:**
  - dx7vb d3ddevice7obj.cpp:126 and d3drmviewport2obj.cpp:224 `_asm FINIT` (x86 only; nothing needed on
    VFP). Built.
  - dx8vb d3dxmath*.cpp: C `#else`. Not built (D3DX8).
- **dplay (built, dnet/*):**
  - callstack.h and ministack.h: x86-only stack capture, debug leak reports only.
  - dndbg.h, osind.cpp ASSERT: DebugBreak.
  - dpnathlp osind.h:198: a WinCE `_ARM_` case inside a comment.
  - dpnbuild.h prints `_ARM_`; it does not select WINCE.
- **DirectPlay 7 (dplay/dplay/dplay, not built):** enum.c:1917 has a C `#else` for the
  stack-restoring callback wrapper. The wrapper exists only to protect x86 against __cdecl callbacks;
  ARM's caller-cleans convention makes the C version correct.
- **SDK headers:**
  - d3dtypes.h and d3d8types.h `#pragma pack(4)` is unconditional, so x86 and ARM get the same layout;
  - dmusicc.h pshpack8;
  - ddraw.h, dsound.h, dinput.h, dplay8.h, dvoice.h, dxfile.h and d3d*.h have no architecture chains;
  - dxhelper.h:73: the non-x86 path sets "no MMX".

---------------------------------------------------------------------------------------------------------

## IIS (inetsrv/iis, inetsrv/iis/inc, public/internal/inetsrv)

### IIS-1. Read-mostly cache (CDataCache) has no memory barriers on ARM
- **Where:** inetsrv/iis/inc/readmost.hxx:47-50, 102-127 and 160-180.
- **Construct:**
  ```
  static void _ReadMemoryBarrier() {
  #if defined(_M_IA64)
          __mf();
  #endif }
  LONG _ReadSequence() const { _ReadMemoryBarrier(); const LONG n = m_nSequence; _ReadMemoryBarrier(); return n; }
  ... Read(): n1 = _ReadSequence(); rtOut = m_tData; n2 = _ReadSequence(); return n1 == n2;
  ```
- **What ARM gets:** a sequence lock whose reader has no hardware barrier.
  - The writer's `InterlockedExchange` does fence on ARM (the MSVC intrinsic has full barriers).
  - But the reader's three loads (seq, data, seq) can be reordered or satisfied out of order by a
    Cortex-A53 or A72 core. A reader can then accept a half-written `DATETIME_FORMAT_ENTRY` / `CDateTime`
    with n1 == n2.
  - x86 is safe because it is TSO (total store order: loads are not reordered with other loads). IA64
    has the `__mf`. The code's own comment names "Alphas and Itaniums".
- **Used by:** iisrtl's datetime cache: svcs/iisrtl/datetime.cxx:155 (`CDataCache<CDateTime>`) and
  inc/datetime.hxx:112-117 (`CDFTCache`). These are the formatted dates of FTP and W3 replies and of the
  log lines. The result is a rare garbled or mixed date or time under concurrent load on a multi-core Pi.
- **Built today:** yes, inetsrv/iis/svcs/iisrtl (iisrtl.dll; the FTP service that runs today uses it).
  iisrearc/core/common/util has its own copy of datetime (IIS queue, IIS 6).
- **Severity:** wrong behaviour (rare corruption of cached data). Confidence: medium. The mechanism is
  sure on ARMv7/v8 SMP. The window is small, so it needs a stress test to see.
- **Override:** none.
- **Fix:** under `_M_ARM` (and `_M_ARM64`), make _ReadMemoryBarrier `__dmb(_ARM_BARRIER_ISH)`. Or simply
  `#define READMOST_INTERLOCKED` for every non-x86: it uses InterlockedCompareExchange, which fences.
- **ARM64:** same (`__dmb(_ARM64_BARRIER_ISH)`).

### IIS-2. SMTP's file-handle cache: `#error "No Target Architecture"` in the isatq entry-point names
- **Where:** inetsrv/iis/svcs/staxcore/fcache2/dll/fcache.cpp:13-33.
- **Construct:**
  ```
  #if defined(_X86_) #define SZATQADDASYNCHANDLE "_AtqAddAsyncHandle@24" ...
  #elif defined(_AMD64_) || defined(_IA64_) #define SZATQADDASYNCHANDLE "AtqAddAsyncHandle" ... "_AtqCloseSocket" ...
  #else #error "No Target Architecture"
  ```
  The names are passed to GetProcAddress on isatq.dll.
- **What ARM gets:** a compile error. fcachdll.lib is linked by svcs/smtp/server, storedrv, aqueue/advqueue
  and smtpdbg, so the whole SMTP service, which XP Pro's IIS 5.1 includes, is blocked.
- **Not built yet:** no staxcore other than ifilter/mimefilt; staxmem is in the IIS queue.
- **Severity:** build blocker for the future build. Confidence: high.
- **Override:** none.
- **Fix:** add `|| defined(_ARM_)` to the 64-bit branch. On ARM the exports are undecorated (atq.h
  `dllexp` __stdcall, no @n on ARM). Check "AtqCloseSocket" against isatq's export: the AMD64 line has a
  stray leading underscore.
- **ARM64:** same.

### IIS-3. staxinc/align.h: `#error "Unknown alignment requirements"`
- **Where:** inetsrv/iis/staxinc/align.h:90-134.
- **Construct:** `#if defined(_X86_) ... ALIGN_LPVOID 4 ... #elif defined(_AMD64_) || defined(_IA64_) ... 8 ... #else #error`
- **What ARM gets:** a compile error in any SMTP/NNTP/staxcore file that includes it. No SOURCES-built
  file was found including it today, but it is in the shared staxinc path.
- **Not built yet.**
- **Severity:** build blocker (latent). Confidence: high.
- **Fix:** ARM takes the x86 values (32-bit pointers), with ALIGN_QUAD/ALIGN_WORST 8.
- **ARM64:** take the AMD64 branch.

### IIS-4. ESE-style sync library (staxcore/sync): RISC branch list without ARM; a generic C `#else` that fails to compile
- **Where:**
  - inetsrv/iis/staxinc/sync.hxx:162-249: `#if _M_IX86 && SYNC_USE_X86_ASM ... #elif _M_AMD64||_M_IA64 (inline Interlocked) #else` with out-of-line declarations.
  - svcs/staxcore/sync/sync.cxx:2903-2944: `#if x86asm #elif MRX000/ALPHA/PPC #else` definitions.
- **Construct:**
  `#else ... return long( InterlockedCompareExchange( (void**) plTarget, (void*) lFinal, (void*) lInitial ) );`
- **What ARM gets:** the out-of-line generic versions, which is fine except that this call uses the
  NT 3.x PVOID signature of InterlockedCompareExchange. It does not compile against XP's
  `LONG volatile*` prototype, or it compiles with a cast warning depending on the port's winbase.h.
  OSTimeHRTInit falls back to QueryPerformanceCounter, which is fine.
- **Not built yet** (SMTP/NNTP).
- **Severity:** build blocker (probable). Confidence: medium.
- **Fix:** put ARM on the AMD64/IA64 inline branch of sync.hxx and skip the sync.cxx `#else`.
- **ARM64:** same.

### IIS-5. IIS setup (iis.dll OC): ARM is reported as "x86" and treated as x86 in the INF's platform filters
- **Where:**
  - inetsrv/iis/setup/osrc/initapp.cpp:1159-1173:
    `m_csPlatform = _T("x86"); if (INTEL) "x86"; if (IA64) "IA64"; if (AMD64) "IA64"; ... if (UNKNOWN) "UNKNOWN";`
    It has no ARM case.
  - Used at helper.cpp:3020-3047 (ProcessEntry_PlatArch: on "x86", entries tagged 1 or 3 run).
  - helper.cpp:10024-10041: string 34000 = "\i386" by default.
  - other.cpp:1109: LoadExeFromResource refuses non-INTEL. That function is unused.
  - other.cpp:588-600: MachineToString, which goes to the log only.
- **What ARM gets:** iis.inf entries marked x86-only (PlatArch 1) are run on ARM, and entries marked
  IA64-only are skipped. For a 32-bit port that is probably the wanted result, but it is by accident. The
  log names the platform "x86".
  - %34000% = "\i386" no longer matters, because tools/xpinfarm.pl gives the card's iis.inf its own
    `[SourceDisksNames.arm]` with `\arm` (see the end).
- **Built today:** yes, setup/osrc/unicode.
- **Severity:** wrong behaviour, mild (suspect: needs a look at which iis.inf ProcessEntry lines carry
  PlatArch=1). Confidence: medium.
- **Override:** ported/.../osrc/dllmain.cpp. It covers the g_szCurrentSubComponent size only.
- **Fix:** add `if (PROCESSOR_ARCHITECTURE_ARM) m_csPlatform = _T("x86");` explicitly, with a comment, or
  "ARM" plus an ARM rule in ProcessEntry_PlatArch. Add an ARM case at helper.cpp:10028 for completeness.
- **ARM64:** must be handled explicitly. Today AMD64 maps to "IA64"; follow that or add "ARM64".

### IIS-6. W3 HTTP header dictionary advertises "UA-CPU: x86"
- **Where:** inetsrv/iis/svcs/irtl/httphdr/tdict.cxx:77 and 94.
- **What ARM gets:** these are test or sample header strings in the dictionary self-test. They are not
  sent.
- **Built today:** yes, irtl/httphdr.
- **Severity:** cosmetic. Confidence: medium.
- No action.

### IIS-7. IIS 6 / http.sys pieces (iisrearc, config): `#error` and x86-only code. Not XP SP1 IIS 5.1; for the checklist only
- **iisrearc/ul/drv/misc.h:1066-1080:** `#if _M_IA64 __mf ... #elif _AMD64_||_X86_ _ReadWriteBarrier ... #else #error Cannot generate memory barriers`.
  This is a build blocker for http.sys (ul.sys). The fix is `__dmb(_ARM_BARRIER_ISH)`: ARM needs real
  barriers here, not just compiler ones. http.sys is XP SP2 and later; it is not built and not in the
  queue.
- **iisrearc/ul/drv/timetrace.cxx:31** RDTSC returns 0 (debug); **ulrtl/misc.h:94** byteswap with a C
  fallback. Fine.
- **iisrearc/ul/ulkd/ds.c:105** and **core/common/dtext/dbginet.cxx:109**: debugger extensions with
  `#error`. Not needed.
- **config/src (catalog, IIS 6):**
  - inc/cmpxchg.h:49-99: non-x86/non-IA64 calls `AlphaInterlockedCompareExchange64`, which is Alpha
    assembler. It is unresolved on ARM, and tslist.cpp uses it. Fix: InterlockedCompareExchange64
    (LDREXD/STREXD).
  - wmi/atl30 (a private ATL 3.0 copy): atlcom.h:3540 and atlwin.h:1456 `#error` thunks. Use the port's
    ported atl30 thunks.
  - shared/util/stackwalk.cpp:184 `#error`.
  - inc/version/*.h: VER_PLATFORMINFO_STR "INTEL X86" by default.
  - Not built (some ported/ files exist in config/src/complib and stores, but no list builds them).
- **ARM64:** same (and the IA64 branches would serve).

### IIS-8. Debug-only x86 stack capture (no action)
- svcs/staxcore/staxmem/exchmem.c:3419-3491 (GetCallStack: on ARM, PC = 0 and IMAGE_FILE_MACHINE_UNKNOWN,
  so no caller info in leak dumps).
- exchmem.c:1438 (virtual heap alignment forced to 4: fine).
- _exchmem.h:23 (the header is 8 bytes on non-x86, which is better).
- basetrac.cpp:60-119.
- webdav _dbg/caldbg.c:597-777 and vmem.c (DBG && x86 page-end heap).
- webdav inc/memx.h:247 and 530 (CVirtualHeap, DBG only).
- admin/adsi helper alocdbg.cxx and otrack.cxx.
- lkrhash/samples.

These are in the IIS queue (staxmem, webdav/_dbg) or not built. Debugging aids only. ARM64: same.

### IIS-9. Kernel-mode SPUD (spud.sys) has no ARM system-service table; unused on XP Pro
- **Where:**
  - svcs/infocomm/spuddrv/sources.inc and i386/sources (`i386_SOURCES=i386\systable.asm i386\sysstubs.asm`),
    with ia64 and amd64 equivalents and no arm one.
  - The user side has a port ARM stub file: ported/.../spud/arm/sources plus spuddrv/arm/*.stb.
- **What ARM gets:** no spud.sys. That is harmless on Workstation: atq only sets `g_fUseDriver = TRUE` in
  the server branch (atqmain.cxx:2655-2688, `if (!TsIsNtServer()) ... else g_fUseDriver = TRUE`).
  iis.inf still creates the SPUD service (Create_Service_SPUD), so setup may log a missing file
  (INF-AUDIT).
- **Not built.**
- **Severity:** feature missing (server only). Confidence: high.
- **Fix:** none for XP Pro. A Server build would need an ARM systable/sysstubs.
- **ARM64:** same.

### IIS-10. Checked and fine in IIS
- **inc/locks.h:98-160** (iisrtl Lock_AtomicCompareExchange/ExchangeAdd/Lock_Yield). Non-x86 uses
  InterlockedCompareExchange and InterlockedExchangeAdd, and Lock_Yield is a no-op (an ARM YIELD would be
  nicer, not needed). The same holds for iisrearc/core/inc/locks.h and lkrhash/src/locks.cpp (generic
  `#else`). iisrtl/locks.cpp has no arch code.
- **iisrtl i386/xcptmisc.asm, iisrtl2 i386, kisrtl i386, iisrearc/core/common/util/i386/stkwalk.asm and
  config/src/shared/chkstk/i386:** not in any SOURCES (no i386_SOURCES), so they are dead files.
- **atq:** no Interlocked*64, no asm, no arch conditionals. The completion-port code is portable.
- **metadata:**
  - metabase.hxx:53 `MD_ALIGN_ADJUST` aligns on non-x86;
  - comobj.cxx (dll and iis51):1988 adds 3 bytes of "alignment fluff" to the required size on non-x86.
  - The two are consistent, and ARM gets the safe RISC behaviour. Built.
- **dcomadm/dll/loadadm.cxx:24-60:** SP3Sig per arch is unused.
- **ftp/perfmon ftpdata.h** (pack 8) and **info/perfmon infodata.h** (pack 4, LONGLONG at offset 4: LDRD
  needs only word alignment): same layout as x86, and producer and consumer are both ARM.
- **asp51 rfs.cpp `__asm int 3`:** only under `_RFS`.
- **cmp/aspcmp finstrm.cpp:134:** a compiler-version workaround.
- **svcs/wam/object/wamxcf.cxx:** already ported (ARM StackWalk with R11 as the frame register).
- **inc/irtlmisc.h ProcessorType():** unused.
- **staxcore/sync OSTimeHRTInit:** the rdtsc path is x86-asm only, and the rest uses
  QueryPerformanceCounter.
- **public/internal/inetsrv:** only MIDL IID split files (ciodmguid.h).
- **iis.inf source disks:** handled by tools/xpinfarm.pl (`[SourceDisksNames.arm]`, `\arm`), so %34000%
  ("\i386") is not used on the card.

---------------------------------------------------------------------------------------------------------

## Areas not covered (or only skimmed)

- **Memory ordering in general.** Only explicit barrier macros and the seqlock were checked. Ad-hoc
  lock-free code was not audited for missing DMBs: "volatile flag" spin-waits, double-checked
  initialisation, dplay fpm pools, the dsound streamer/dmusic sink threads, and the atq context states.
  ARM-SWEEP.md also did not cover this, and it is the most likely remaining class of ARM-only bugs in these
  threaded services.
- **Calling-convention and argument-count mismatches in callbacks**: COM thunks, DirectX callbacks to
  apps, ISAPI/filter entry points with 64-bit arguments. These were not grepped systematically; only the
  dplay enum wrapper was read.
- **The bodies of the D3D C spans and the setup and walk code.** They were read only where an `_X86_`
  chain sat. The magic-number float tricks (g_dSnap, FLOAT_TO_FIXED unions) assume IEEE little-endian and
  round-to-nearest, which ARM VFP satisfies. They were not compared numerically.
- **IIS staxcore, smtp, nntp and webdav in depth.** Only the chains and asm were looked at; SMTP itself has
  none.
- **iisrearc (IIS 6) and config (catalog)** only as far as listed in IIS-7.
- **The port's srcmacro.sh evaluation** of `!if !($(AMD64) || $(IA64))` (DX-3) was not traced.
- **INF-side architecture logic** (dxdiag, dsound and directx INF sections) was left to INF-AUDIT.txt.
- **dmusic's kernel synth** and **dsound's kernel-mode pieces** in drivers/wdm/audio are out of this tree.

## Things checked and found already handled

- **dsound:** `-DNot_VxD` keeps dsoundi.h from forcing `_X86_`, and all USE_INLINE_ASM code has C
  equivalents (DX-7).
- **MixMulti\* (DX8 multibuffer) dmsynth mixers:** the C branch saturates correctly. csynth StartMix and
  FinishMix use the C `#ifndef i386` versions.
- **dmusic system clock** falls back to timeGetTime (DX-6).
- **D3D rasterizer and pipeline FP and MMX selection:** ARM gets the C lists and paths (DX-4).
- **dxkernel** exports and probe address (DX-10).
- **dinput** asm is all Win95 or debug, or has a C alternative (DX-8).
- **IIS locks, atq and metabase alignment;** iis.inf `\arm` source disks (IIS-10).
- **wamxcf.cxx** ARM stack walk and **osrc/dllmain.cpp** buffer: ported.
- **All other ported/ files under multimedia/directx and inetsrv/iis** are compiler-conformance edits with
  no architecture content.
