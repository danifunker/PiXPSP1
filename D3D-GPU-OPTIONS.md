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

## Decision (the user, 2026-12-02): option A. Built the same day: pixpd3d8.dll

"Yes go with that recommendation." What is there (`ported\multimedia\directx\dxg\swrast\pixpd3d`, the
port's own; in the component list and the layout):

- **pixpd3d8.dll**, a software device in the sense of `d3d8\fw\swddi.c` (`D3D8GetSWInfo`: capabilities,
  formats, callbacks), written on the callbacks themselves. Microsoft's framework for such devices
  (`dxg\swrast\inc\dx8sddifw.h`, 7400 lines of templates of 2000) does not compile with today's compiler
  (dependent names without `typename`, a template as its own argument) and was left alone; the reference
  device (`ref8\drv`) was the guide for what the run-time sends.
  - `main.cpp`: capabilities (no hardware transformation: d3d8.dll transforms, lights and clips, and runs
    vertex shaders; four texture stages; no pixel shaders), the formats (X8R8G8B8, A8R8G8B8 and R5G6B5 as
    targets and textures; the 16 bit alpha formats, R8G8B8, A8, L8, A8L8 and DXT1 to DXT5 as textures;
    D16, D24S8, D24X8),
    the OpenGL context (on a window of the device's own that is never shown).
  - `surface.cpp`: the surfaces the run-time has the device allocate (back buffers, depth buffers,
    textures of the default and managed pools, vertex and index buffers) are plain memory, which is what
    the run-time presents a back buffer from; beside each an OpenGL texture brought up to date from the
    memory when it was written (Lock) and read back into it after it was drawn to (the end of a scene, a
    lock of a target).
  - `context.cpp`: the command stream (DrawPrimitives2): render states, texture stage states, viewport,
    target, clear, the stream and index sources, the five draw commands of Direct3D 8 and the clipped fan.
  - `state.cpp`: a frame buffer object on the target's texture; one vertex shader that makes clip
    coordinates of screen coordinates and 1/w; a fragment shader written for each combination of texture
    stage states, specular, fog and alpha test the program uses (all operations of the fixed function
    but bump mapping); depth, stencil, blending, culling, fill and shade mode, colour mask, Z bias.
    Row y of Direct3D is drawn to row y of OpenGL, so nothing is turned over between memory and texture,
    and only the sense of rotation differs.
- **d3d8.dll, changed in one place** (`fw\enum.hpp`, `enum.cpp`, `dxgcreat.cpp`, `fe\d3ddev.cpp`): when
  the object is made and the display driver accelerates nothing, pixpd3d8.dll is loaded and registered as
  RegisterSoftwareDevice registers a device; a request for D3DDEVTYPE_HAL (the capabilities, the format
  checks, CreateDevice) is served by it, and the capabilities and creation parameters say HAL.
- **In the emulator** (softpipe; slot 2's installation of card81 with the files copied in):
  `ddtest d3d8hal` (new: `ported\sdktools\ddtest\d3d8test.c`) creates the HAL device with a depth buffer
  and finds every pixel it looks for: the clear, a shaded triangle, a square of untransformed vertices
  with a 2 x 2 texture (the four texels), a half transparent triangle over the clear, the same triangle
  kept out by the depth test; 60 frames of a turning triangle in 8 seconds. **Irrlicht's Direct3D 8
  driver** (`irrtest d3d8`, which on the reference device "ended without a word") draws its lit,
  chequered cube and sphere, resets the device on the resize, 5.7 frames a second (its OpenGL driver on
  the same softpipe: 3.8). The device's log (PIXPD3D_TRACE=1: pixpd3d8.log) names no command it does not
  know and no shader that fails.
- **On the 3D core of a Pi 4 (the user, 2026-12-02, pi4-d3d-test2.zip): all right.** The catalog added and
  both DLLs "trusted"; `ddtest d3d8hal` on "OpenGL 3.1 Mesa 24.0.9, V3D 4.2.14" at 1920x1080: every pixel
  as wanted (the DXT1 block among them), **1035 frames in 10 seconds** (the emulator: 58 in 8);
  `irrtest d3d8` **108.9 frames a second**, `irrtest opengl` on the same core 121.7. The log of the device
  names nothing it does not know.
- `pi4-test/pi4-d3d-test2.zip` (test-d3d.cmd: adds the catalog of its files,
  installs d3d8.dll and pixpd3d8.dll, runs `ddtest d3d8hal` and irrtest on Direct3D and on OpenGL).
- *DXT textures* (the same day): decoded by the device (`surface.cpp` DecodeDxt) when a texture is brought
  to OpenGL, because the 3D core of the Pi 4 has no S3TC; `ddtest d3d8hal` draws a DXT1 block and finds
  its two colours. pi4-test/pi4-d3d-test2.zip has this build; card85 does not.
- *Cube textures* (the same day): six chains of levels under one OpenGL cube texture (the faces of Direct3D
  and of OpenGL are the same images in the same order); `ddtest d3d8hal` finds the colour of the face a
  direction looks at, for two directions (emulator). Not as targets; one in system memory is not known as a cube.
- *Not there*: pixel shaders (1.x, assembly: a translator to GLSL); volume textures;
  bump mapping; point sprites; W buffer and W fog (Z is used); more than four stages;
  anisotropic filtering; multisampling. Direct3D 7 and earlier (DirectDraw's `d3dim`) still draw in
  software. A frame is read back and shown by the run-time through GDI, as OpenGL's frames are: the
  flip of the display driver would serve both.

## Direct3D 7 and before on the same device (2026-12-02, the user: "Cube textures, then D3D and earlier")

d3dim700.dll (Direct3D 7) and d3dim.dll (6 and before) take every device from a "HAL provider"
(`d3d\dx7\inc\halprov.h`): the rasterizers are providers inside them, the reference device one in
d3dref.dll. pixpd3d8.dll is one more (`dx7.cpp`: `PixpGetHalProvider7`, `PixpGetHalProvider6`), and
both DLLs give it for IID_IDirect3DHALDevice (`rast\d3dif\swprov.cpp`; in the front ends the places that
take the HAL device for a driver of DirectDraw's: `dx7\fe\d3ddev.cpp`, `dp2hal.cpp`, `d3dcreat.cpp`;
`dx6\d3dim\dp2hal.cpp`, `haldrv.cpp`, `d3ddev.cpp`, `d3dcreat.cpp`).

- It is driven as a device of the DirectX 6 kind, as the rasterizers are: DrawPrimitives2 with the draw
  commands of that time (a start vertex and a count; 16 bit indices in the stream; the clipper's fans
  and lines with their vertices in the stream; the points, lines and triangles of an execute buffer),
  and callbacks for the target, the clear, the scene and the textures. The render states of Direct3D 5
  for the one texture (handle, blend, filters, address) are taken as the stage states they became.
- **The surfaces are DirectDraw's, in system memory** (DirectDraw has no driver here). The device keeps a
  record of each it is shown (target, depth buffer, texture and its levels) and brings its memory to
  the OpenGL texture when DirectDraw's count of the changes of its contents (dwContentsStamp, which
  the device sets going) has moved: a texture or a target the program locks, blits to or draws on with
  GDI is seen again at the next draw, with no word from Direct3D. The frame is read back into the
  target's memory at the end of the scene, where DirectDraw flips or blits it from.
- **In the emulator**: `ddtest d3dhal` (Direct3D 7: depth buffer, a 2 x 2 texture, the same texture
  after two texels were written again, a triangle behind) and `ddtest d3d3hal` (IDirect3DDevice3: a
  viewport object that clears, D3DTLVERTEX, a texture object, TEXTUREMAPBLEND and the old filter states)
  find every pixel they look for; `ddtest d3d8hal` as before.
- **On the 3D core of a Pi 4 (the user, 2026-12-02, pi4-d3d-test3.zip): all three right.** Direct3D 6
  (IDirect3DDevice3): every pixel; Direct3D 7: every pixel, the rewritten texture among them, **671
  frames in 10 seconds** (each blitted to the window by DirectDraw); Direct3D 8: every pixel with the
  DXT1 block and the cube texture, 1022 frames in 10 seconds; Irrlicht on Direct3D 8 106.9 frames a second.
- **Colour keyed textures** (the same day): a texture without alpha whose surface has a source colour key
  is brought to OpenGL with alpha 0 where the key is; with D3DRENDERSTATE_COLORKEYENABLE the shader drops
  those texels, without it they are drawn in their colour. `ddtest d3dhal` checks both (emulator).
- **Surfaces asked for in video memory** (the same day): DirectDraw, which has no driver, refused them
  (DDERR_NODIRECTDRAWHW), and a program that uses a hardware device asks for exactly those. ddraw.dll
  (`dd\ddraw\main\ddcsurf.c`, the port's change) now makes such a surface in system memory; `ddtest
  d3dhal` asks for its target and depth buffer that way (emulator). The capabilities of DirectDraw
  itself still say "no hardware".
- *Not there*: palettized textures; a colour key on a texture that has alpha; a target the
  program reads in the middle of a scene has the frame only after the scene's end; the ramp and MMX
  device names are the rasterizers still.
- **On the 3D core of a Pi 4 (the user, 2026-12-02, pi4-d3d-test4.zip): right.** With the ddraw.dll that
  makes video memory requests in system memory and the colour keys: Direct3D 7 finds every pixel (the
  target and the depth buffer asked for in video memory; key on, key off), 657 frames in 10 seconds;
  Direct3D 6 and 8 as before (1009 frames); Irrlicht 105 frames a second; five files "trusted".
