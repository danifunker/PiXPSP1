# Files of FFmpeg

The files here are part of [FFmpeg](https://ffmpeg.org/), release **4.4.5** (`VERSION`), copied from its
source archive `ffmpeg-4.4.5.tar.xz` (`https://ffmpeg.org/releases/ffmpeg-4.4.5.tar.xz`, SHA-256
`f9514e0d3515aee5a271283df71636e1d1ff7274b15853bcd84e144be416ab07`). FFmpeg is free software; these files
are under the **GNU Lesser General Public License, version 2.1 or (at your option) any later version**
(`COPYING.LGPLv2.1`, `LICENSE.md`; `CREDITS` for who wrote it). Each file keeps its own notice. No file of
FFmpeg that is under the GPL is here, and the configuration enables nothing of the GPL or of the nonfree
parts (`--enable-gpl`, `--enable-nonfree` are not given; configure says "License: LGPL version 2.1 or
later"). The licence of FFmpeg covers these files and the libraries built of them; it does not change the
terms of anything else in this repository.

## What the port uses it for

`mpgcodec.ax`, the port's "MPEG Video Codec" and "MPEG Audio Codec" for DirectShow
(`ported/multimedia/dshow/filters/mpeg1/codec`), in place of XP's, whose source is in no Microsoft tree.
The DLL links FFmpeg statically: `build/make-ffmpeglib.sh` builds `obj/xp/lib/ffmpeg.lib` of the files here
and `obj/xp/lib/mpglavc.lib` of the port's C that calls it (`codec/lavc/mpglavc.c`), and the component
links both. The filters themselves are the port's own code. Anyone may rebuild `mpgcodec.ax` with a
modified FFmpeg from these files and the scripts named below, as the LGPL requires of a work that links a
library statically.

Decoders: `mpeg1video`, `mpeg2video`, and the fixed-point MPEG audio decoders `mp1`, `mp2`, `mp3` (layers
I, II, III: they make 16-bit samples, which is what the filter delivers, and need no floating point in the
decoding). Parsers: `mpegvideo`, `mpegaudio` (they cut the splitter's stream into frames). Bitstream
filters: `null` only. Nothing of libavformat, libswscale, libswresample, libavfilter, libavdevice,
libpostproc; colour and sample conversion are the filters' own.

Built without assembler (FFmpeg's generic C: `--arch=c --disable-asm --disable-inline-asm`, every
`ARCH_` and processor extension 0), without threads (`HAVE_THREADS` 0), without network, by Microsoft C
for ARM (Thumb-2) for Windows XP's `msvcrt.dll`.

## What is here

- the sources of the objects of the libraries that `mpgcodec.ax` links (`SOURCES`), and every header of
  FFmpeg they include, as the release has them (five headers of `libavformat/` among them, which
  `libavcodec/mpegaudio_parser.c` includes for the sizes of ID3v1 and APE tags: nothing of libavformat is
  compiled or linked);
- `gen/` — what FFmpeg's `configure` and `make` generate in a build directory: `config.h`,
  `libavutil/avconfig.h`, `libavutil/ffversion.h`, `libavcodec/codec_list.c`, `parser_list.c`,
  `bsf_list.c`, and `objects.lst`, the objects of that configuration. Made by `tools/ffmpeg-config.sh`,
  which runs `configure` on the host for the choice of components and then sets every line of `config.h`
  that describes the system, the compiler, the C library or the processor for the target (its table
  says why each is what it is);
- `patches/` — the port's changes to FFmpeg's files: **none**. Everything here is as FFmpeg released it.
  What the system lacks is a matter of configuration: `snprintf`, `vsnprintf` and `strtod` of C99 come
  from FFmpeg's own `compat/` as configure arranges it for an old msvcrt, the C99 functions of `math.h`
  that XP's `msvcrt.dll` does not export from `libavutil/libm.h`.

## Building

`build/make-ffmpeglib.sh` (run from the build directory; `build/make-xplib.sh
multimedia/dshow/filters/mpeg1/codec` calls it first, and it does nothing when its inputs have not
changed). To move to another release or change the configuration:

1. `tools/ffmpeg-config.sh [TREE]` — the configuration, from a whole tree of the release;
2. `FFMPEG=TREE FORCE=1 build/make-ffmpeglib.sh`, then `build/make-xplib.sh
   multimedia/dshow/filters/mpeg1/codec` — the libraries of all the configuration's objects, and the
   DLL with its map;
3. `tools/ffmpeg-vendor.sh [TREE]` — copies here what the DLL links, with the headers, and applies
   `patches/`;
4. `FORCE=1 build/make-ffmpeglib.sh` and the component again, from the files here.
