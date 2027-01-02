//
// The configuration of FFmpeg (third_party/ffmpeg/gen/config.h) for a platform whose compiler is clang, which
// compiles it against Wine's headers of the C run-time and not Microsoft's (build/make-ffmpeglib.sh): what those have.
//

#include_next "config.h"

#undef HAVE_HYPOT
#define HAVE_HYPOT 1            // (inline in math.h)

// A function marked cold is compiled for size, and the pass of LLVM that makes instructions short then changed the
// saves of the prologue behind their unwind codes ("Prologue in ... has 28 bytes, but unwind codes describe 24").
// The mark is not given until the compiler that has this corrected is the one installed (docs/porting-guide.md)
#define cold
