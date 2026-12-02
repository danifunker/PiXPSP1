# Direct3D on the 3D core: the options (2026-12-02, for the user to choose)

Asked 2026-12-01: "Are we doing DirectDraw yet?", "DirectDraw / D3D?". This is a survey from the source
trees, nothing built. What is there today is in GAPS.md: ddraw.dll with its software layer, Direct3D up to 7
through the software rasterizers, Direct3D 8 through d3dref8.dll (the reference rasterizer: right and slow).
OpenGL runs on the core of the Pi 4 since 2026-12-01 (MESA-PORT.md), which is what every option below
stands on.

## What XP's own Direct3D 8 gives us

`multimedia\directx\dxg\d3d8\fw` (d3d8.dll, built from source here) reaches a device in two ways:

- the hardware device (D3DDEVTYPE_HAL): the DirectDraw/Direct3D driver interface of the display driver, in
  the kernel, fed the "DrawPrimitives2" command stream;
- a **software device in a DLL** (D3DDEVTYPE_REF, D3DDEVTYPE_SW): `swddi.c` loads a DLL and asks its
  `D3D8GetSWInfo` for capabilities and callbacks, the same command stream delivered in user mode.
  d3dref8.dll is one; `IDirect3D8::RegisterSoftwareDevice` takes another. The tree has Microsoft's
  framework for writing one (`dxg\swrast\inc\dx8sddifw.h`), a sample (`dxg\swrast\sample`) and the RGB
  rasterizer (`dxg\swrast\rgb`).

d3d8.dll does transformation and lighting itself for a device that does not (its own pipeline, `d3d8\tnl`),
so such a device gets transformed, lit vertices and render and texture stage states.

## Option A: a Direct3D 8 device DLL that draws with OpenGL (recommended first)

A DLL on Microsoft's software device framework whose callbacks draw with OpenGL (so with Mesa: the core of
the Pi 4, softpipe elsewhere): vertex buffers of transformed vertices, texture stage states as a GLSL or
fixed function set-up, the render states (depth, blending, fog, culling), textures and render targets as
OpenGL textures and framebuffer objects, the present as SwapBuffers. d3d8.dll, changed in one place, gives
it to a program that asks for the HAL device.

- For: XP's own run-time stays as it is and decides what a program sees; the piece to write is bounded (the
  command stream is documented by the sample and the reference rasterizer in the tree); no code from outside.
- Against: Direct3D 8 and its fixed function first; vertex and pixel shaders of Direct3D 8 (assembly, 1.x)
  would need a translator to GLSL, a later step; Direct3D 7 and earlier come through DirectDraw's own
  path (`d3dim`, the same command stream one version older) and need the same treatment there; hardware
  transformation is given up (the processor does it), which a Pi 4 can afford for games of that time.
- Checkable in the emulator on softpipe (slow, right or wrong), then on the Pi 4.

## Option B: Mesa's own Direct3D 9 ("Gallium Nine")

Mesa has a Direct3D 9 implementation that sits directly on a Gallium driver (`src/gallium/frontends/nine`),
without OpenGL in between. It is made for Wine on Linux; here it would need its window and present side
written (as wgl.c was changed for OpenGL), and a d3d9.dll in front of it.

- For: fast, complete Direct3D 9 with shaders, the same driver stack as OpenGL.
- Against: XP SP1 has no Direct3D 9 at all (DirectX 8.1): this adds a version, it does not accelerate what
  is there. Direct3D 8 programs would need a Direct3D 8 on top of it (d3d8to9, a separate project, BSD
  licence), Direct3D 7 and DirectDraw nothing. More of Mesa to build and keep.

## Option C: Wine's Direct3D (wined3d)

Wine implements ddraw, d3d8 and d3d9 on OpenGL in one library. Approved as a source of last resort
(memory: "Wine is the last resort").

- For: everything from DirectDraw to Direct3D 9 in one go, well tested with games.
- Against: it replaces XP's own ddraw.dll and d3d8.dll (the opposite of "align with XP"); it wants a newer
  OpenGL than 3.1 for its main path and falls back to an old one that is no longer cared for; large, GNU C,
  and built on Wine's internals. The biggest job of the three and the least XP.

## 2D DirectDraw (blits, flips, overlays) and video

Separate from the above: a DirectDraw driver part in the display driver (bcmvideo) for flips and blits, and
overlays for video playback. Flipping would also be the right way to show OpenGL frames (today each is read
back and drawn by GDI). Not scoped here.

## Recommendation

A first (XP's run-time, our device, on the OpenGL we have), with the present path shared with OpenGL; B
later if Direct3D 9 programs matter; C not unless A turns out not to carry real games.

## Decision (the user, 2026-12-02): option A

"Yes go with that recommendation." Started the same day, nothing built yet:

- *Where d3d8.dll takes the device*: `fw\ddgdi32.c` D3D8CreateDirectDrawObject loads d3dref8.dll for
  D3DDEVTYPE_REF and takes the function of RegisterSoftwareDevice for D3DDEVTYPE_SW; `fw\swddi.c`
  SwDDIMungeCaps asks it (`D3D8GetSWInfo`) for the capabilities, the texture formats and the callbacks and
  puts them in place of the display driver's. `fw\enum.cpp` keeps the capabilities by type (HAL, REF, SW).
  The one change to make there: with no Direct3D in the display driver, a request for D3DDEVTYPE_HAL
  is served by the port's device DLL, loaded as d3dref8.dll is.
- *Microsoft's sample device* (`dxg\swrast\sample`, on the framework `dxg\swrast\inc\dx8sddifw.h`) does not
  compile here yet: the public d3d8types.h and the private d3d8typesp.h of `dxg\inc` both come in
  ('_D3DVIEWPORT8' redefined). First thing to settle, then the device is written on that framework.
