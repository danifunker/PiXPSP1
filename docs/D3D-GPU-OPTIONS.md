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

## Frames without the read-back, and pixel shaders (2026-12-02, the user: "finish up the last of the frames without read-back and pixel shaders")

**Showing a frame.** Until now every frame was read back from the texture it was drawn to into plain
memory at the end of the scene, and the run-time or DirectDraw copied that memory to the window with GDI.
Now the device shows the frame itself and reads back only when someone wants the pixels:

- `surface.cpp` `Show`: the OpenGL context of the device is made current on the window of the program
  (which takes the pixel format of the device's own window, once), the texture is copied to the window's
  back buffer by glBlitFramebuffer (stretched there, where GDI stretched before) and SwapBuffers shows it,
  the one copy to the screen OpenGL's own frames take. Only a whole surface to the whole of a window;
  anything else, and a window that has another pixel format, goes from memory as before.
- Direct3D 8: `d3d8\fw\ddgdi32.c` (DdBlt, the port's change) asks the device before a surface of a
  software device goes through GDI: `PixpPresent` (shown: nothing left to do; not shown: the memory is
  brought up to date first) and `PixpSurfaceSync` for a destination. The read-back at the end of a scene
  is gone; a lock of the back buffer reads it back as before.
- Direct3D 7 and before: the surfaces are DirectDraw's, and DirectDraw read them with no word to the
  device. ddraw.dll now has `DDPixpRegister` (`dd\ddraw\main\ddsacc.c`; the device registers when its
  first context of that kind is made): it tells the device before the memory of a surface is given out
  (InternalLock: Lock, GetDC, the locks of the emulated blits), before Blt, BltFast and AlphaBlt work on
  the memory of system memory surfaces (which they do without a lock: found by the window staying grey),
  and before a flip; and a plain Blt of a surface the device drew to, to the primary surface and the
  window of its clipper (or of the exclusive mode), the device shows itself. With an older ddraw.dll the
  device reads every frame back as before. A record of a surface that goes is read back first.
- **Only where OpenGL draws with a 3D core.** On softpipe the frame is in plain memory already and the
  copy through OpenGL is drawn pixel by pixel: in the emulator 1.5 s for 256 by 256 stretched to 512 by
  386, against 0.1 s for the whole frame before. So the device shows by OpenGL unless the renderer is
  softpipe, llvmpipe or GDI Generic; `PIXPD3D_PRESENT=1` or `0` in the environment says which whatever
  the renderer (1 is how the path was tested in the emulator; 0 is the way back on a board). The log
  (PIXPD3D_TRACE=1) says which, and for the first eight frames shown by OpenGL where the time went.
- pixpgl.dll: the buffers of a window (PIPE_BIND_DISPLAY_TARGET) are in raster order on the 3D core
  (`v3d_resource.c` of the overlay). They were tiled, and each frame shown was taken out of the tiled
  order into a buffer made for it before GDI copied it; now GDI copies from the mapping of the buffer
  itself. For OpenGL programs too. **Not run on a Pi 4.**
- **In the emulator** (softpipe, PIXPD3D_PRESENT=1): `ddtest d3d8hal`, `d3dhal` and `d3d3hal` now also
  read the window after the presentation (GetPixel) and find the clear and the texels there, stretched;
  Irrlicht draws. Without the variable (frames from memory): the same checks (for Direct3D 7 and before only after the
  correction of DirectDraw below), 65 frames in 8 seconds (Direct3D 8), 61 (Direct3D 7), Irrlicht 6.0 a
  second, as before the change.
- *Not there*: a part of a surface or a part of a window by OpenGL; a flip in the exclusive mode by
  OpenGL (it is read back and flipped by DirectDraw); the copy to the screen itself (GDI, from the
  mapped buffer): a flip of the display driver, or the core drawing into the frame buffer, would save
  it. A thread other than the one that draws cannot have the context while that one holds it: a lock
  from such a thread gets the memory as it was.

**Pixel shaders** (`pshader.cpp`): versions 1.0 to 1.3 (the capabilities say 1.3; MaxPixelShaderValue 1).
The device keeps the token list of each shader (D3DDP2OP_CREATEPIXELSHADER, DELETE, SET, SETPIXELSHADERCONST)
and writes it out as the statements of a GLSL fragment shader, between the start (samplers, coordinates)
and the end (alpha test, fog) the fixed stages already had: registers as variables of four components,
source selectors and modifiers (negate, bias, signed, complement, x2), destination masks, shifts and
saturation, an instruction issued together with the one before it (+), the constants as uniforms or as
`def` gave them, and the texture instructions: tex, texcoord, texkill, texbem and texbeml (the bump
matrix and luminance of the stage as uniforms), texreg2ar, texreg2gb, texreg2rgb, texm3x2pad/tex/depth,
texm3x3pad/tex/spec/vspec, texm3x3, texdp3, texdp3tex; mov, add, sub, mul, mad, lrp, dp3, dp4, cnd, cmp.
With a shader set, every stage has its texture and the operations of the stages count for nothing; the
specular colour is not added. A program made of a shader goes with the shader.
- **In the emulator**: `ddtest d3d8hal` makes two shaders from tokens written out in the test (a texture
  times a constant set by the program; a `def`, `1 - r1` and an instruction issued with another) and
  finds the five pixels it looks for.
- The translator also knows the instructions of 1.4 (texld, texcrd, phase, bem, the six registers), but
  1.4 means six textures at a time and the device has four stages: not offered, never run.
- Irrlicht asks for shader materials once the device has pixel shaders and assembles them with D3DX,
  whose assembler the port does not have: `D3DXAssembleShader` answered E_NOTIMPL with no error text,
  which Irrlicht takes for success (it read the code that was not there: access violation). It now
  returns the reason as text (`D3DXCreateBuffer`, ID3DXBuffer: written), as D3DX does for a shader that
  does not assemble; Irrlicht says so and goes on without those materials.
- *Not there*: the shader assembler of D3DX 8 (so a program built here cannot make a shader from text;
  a program that brings its tokens, or its own D3DX, can); 1.4; signed texture formats (texbem reads the
  bump map as it is); the clamping of intermediate values to -1..1.

**Nothing of Direct3D 7 and before reached the window (found 2026-12-02 by the new check of the window;
there since the device for them was written that morning).** The checks before read the memory of the
target, which was right; the window stayed grey, in the emulator and so, in all likelihood, in the user's
runs of pi4-d3d-test3 and test4 on the Pi 4 (which sent text files back, and the frame counts counted
blits that showed nothing). The cause was in DirectDraw, not in the device: opengl32.dll of XP makes a
DirectDraw object and a primary surface of its own when it is loaded (`opengl\client\dllinit.c`: "direct
screen access"), the second primary surface of a process shares the first one's, and `ddcsurf.c` gives
that surface the pitch of the mode again: 1024 for 1024 pixels of 32 bits, where its memory has the
pitch of a DIB, 4096. The port's emulation (`ddhel`) refuses to show a primary whose pitch is not a
DIB's, and said nothing. So from the moment a program of DirectDraw loaded OpenGL (pixpd3d8.dll does;
d3dim700.dll loads it at EnumDevices, for the software devices too) nothing it drew to the primary
surface was seen, and a lock of it gave the wrong pitch. Found by a square filled after each step of
`ddtest d3d` (DDTEST_PROBE=1: shown until opengl32.dll is loaded, never after; the fill in the memory,
pitch 1024). `ddhel.c` (the port's own) now gives a primary surface that has its memory the pitch of
a DIB whenever it is created again, and whenever it is described.
