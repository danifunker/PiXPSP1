//
// The configuration of FFmpeg (third_party/ffmpeg/gen/config.h) for a platform whose compiler is clang, which
// compiles it against Wine's headers of the C run-time and not Microsoft's (build/make-ffmpeglib.sh): what those have.
//

#include_next "config.h"

#undef HAVE_HYPOT
#define HAVE_HYPOT 1            // (inline in math.h)
