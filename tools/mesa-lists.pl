#!/usr/bin/perl
# mesa-lists.pl COMPILE_COMMANDS.JSON OUTDIR: from the list of what Mesa's own build compiles (tools/mesa-gen.sh),
# the three files build/make-mesalib.sh reads, for the ICD of the port (the core of Mesa, its compilers, the
# Gallium helpers, the software driver softpipe, the wgl front end):
#   SOURCES       the sources, by their path in the tree of Mesa ("gen/" before one of the generated ones)
#   INCLUDES      the include directories, the same for every source (the union of what Mesa gives each)
#   pixp_mesa.h   the definitions Mesa's configuration gives on the command line, as a header included
#                 ahead of every source (the ones of Linux alone left out, those of Windows added)
# Left out: tests and tools, the Linux window system and DRM parts, x86 code, the video layer.
use strict; use warnings; use JSON::PP;
my ($json, $out) = @ARGV; die "usage: mesa-lists.pl compile_commands.json OUTDIR\n" unless $out;
local $/; open my $f, "<", $json or die "$json: $!\n"; my $j = decode_json(<$f>); close $f;
# (definitions of the Linux configuration that do not hold for Microsoft C and Windows XP)
my $drop = qr/^(HAVE_PTHREAD\w*|HAVE_DLADDR|HAVE_POSIX_MEMALIGN|HAVE_MKOSTEMP|HAVE_MEMFD_CREATE|HAVE_FLOCK|HAVE_STRTOK_R|HAVE_GETRANDOM|
  HAVE_DL_ITERATE_PHDR|HAVE_LINUX_FUTEX_H|HAVE_ENDIAN_H|HAVE_DLFCN_H|HAVE_SYS_SHM_H|HAVE_CET_H|HAVE_SYS_INOTIFY_H|HAVE_XLOCALE_H|
  HAVE_LIBDRM|HAVE_ZLIB|HAVE_COMPRESSION|_GNU_SOURCE|_FILE_OFFSET_BITS|HAVE_SYS_SYSCTL_H|HAVE_UNISTD_H|HAVE_SECURE_GETENV|
  HAVE_PROGRAM_INVOCATION_NAME|HAVE_ELF_TLS|HAVE_REALLOCARRAY|HAVE_FMEMOPEN|HAVE_QSORT_S|HAVE_GNU_QSORT_R|HAVE_BSD_QSORT_R|
  HAVE_DIRENT_D_TYPE|HAVE_RANDOM_R|HAVE_SYSMACROS_H|HAVE_LINUX_UDMABUF_H|HAVE_NO_AUTOVECTOR|USE_ELF_TLS|HAVE_OPENMP|
  HAVE_PIPE_LOADER_DRI|HAVE_POSIX_FALLOCATE|HAVE_LIBUDEV|HAVE_GETTID|HAVE_ALLOCA_H|HAVE_SHA1|HAVE_VISIBILITY|ENABLE_SHADER_CACHE|
  HAVE_DRM|HAVE_BUILD_ID|HAVE_UINT128|USE_GCC_ATOMIC_BUILTINS|HAS_SCHED_H|HAS_SCHED_GETAFFINITY|ALLOW_KCMP|MAJOR_IN_SYSMACROS|
  HAVE_VC4|HAVE___BUILTIN\w*|HAVE_FUNC_ATTRIBUTE\w*|__STDC_\w*|HAVE_X86\w*|USE_X86\w*|USE_SSE\w*|HAVE_GCC\w*|HAVE_CLOCK\w*|
  HAVE_DLVSYM|WITH_XMLCONFIG|HAVE_ISSIGNALING|HAVE_BSD_STRING|HAVE_STRTOD_L|HAVE_GETAUXVAL|HAVE_ELF_AUX_INFO|HAVE_SYS_AUXV_H|
  HAVE_LIBELF|WITH_LIBEXPAT|HAVE_ZSTD|DRI_\w*|GLX_\w*|HAVE_X11\w*|MAPI_MODE_BRIDGE|HAVE_SCHED\w*|HAVE_LINUX\w*|HAVE_DL)$/x;
my $keep = qr{^(\.\./\.\./src/src|src)/(util|c11|compiler|mesa|gallium/auxiliary|gallium/drivers/softpipe|gallium/drivers/v3d|broadcom/(?:cle|clif|common|compiler|qpu)|mapi)/};
my $skip = qr{/tests?/|simulator|program/dummy_errors|cle/v3d_decoder|/clif/|(?<!alpha|depth)_test\.|test_optpass|stw_gdishim|/drm/|/loader/|osmesa|/dri/|pipe-loader|/x86|_sse|sse_minmax|sse2|sse41|_avx|ssse3|blake3_neon|\.S$|/vl/|threads_posix|renderonly|
  compiler/glsl/main\.cpp|compiler/glsl/test\.cpp|standalone|glcpp/glcpp\.c|spirv2nir|vtn_bindgen|
  /es1api/|/es2api/|glapi_dispatch|glapi_entrypoint|glapi_getproc|glapi_nop|mapi/glapi/glapi\.c|u_execmem|bridge|fossilize|mesa_cache_db|
  u_debug_stack_android|/driconf|anon_file|os_memory_fd|u_sync_provider|u_printf\.cpp|build_id|rb_tree_test|
  sparse_array|/perf/|u_trace|cnd_monotonic|format_utils_test}x;
my (%src, %inc, %def);
for my $e (@$j) {
    my ($file, $cmd) = ($e->{file}, $e->{command});
    next unless $file =~ $keep; next if $file =~ $skip;
    (my $rel = $file) =~ s{^\.\./\.\./src/}{}; $rel = "gen/$rel" unless $file =~ m{^\.\./\.\./src/};
    1 while $rel =~ s{[^/]+/\.\./}{};
    # (a source of the v3d driver compiled once for each version of the core: "path:V3D_VERSION=42")
    my ($ver) = $cmd =~ /-DV3D_VERSION=(\d+)/;
    $rel .= ":V3D_VERSION=$ver" if $ver;
    $src{$rel} = 1;
    while ($cmd =~ /(?:^|\s)(-[ID])\s*('[^']*'|"[^"]*"|\S+)/g) {
        my ($k, $v) = ($1, $2); $v =~ s/^['"]|['"]$//g;
        if ($k eq "-D") { my ($n, $val) = $v =~ /^([^=]+)(?:=(.*))?$/s; next if $n =~ $drop || $n eq "V3D_VERSION" || $n eq "V3D_BUILD_NEON"; $def{$n} = defined $val ? $val : "1"; }
        else { $v = $v =~ m{^\.\./\.\./src(/.*)?$} ? ($1 // "") =~ s{^/}{}r : "gen/$v"; $v =~ s{/$}{}; $inc{$v eq "" ? "." : $v} = 1; }
    }
}
# (what the Linux configuration does not compile: the threads of Windows, and the ICD's own parts)
$src{$_} = 1 for qw(src/mapi/entry.c src/mapi/shared-glapi/glapi.c src/mapi/shared-glapi/stub.c src/mapi/shared-glapi/table.c src/mapi/pixp_bridge.c src/c11/impl/threads_win32.c src/gallium/winsys/sw/gdi/gdi_sw_winsys.c src/gallium/targets/wgl/wgl.c src/gallium/winsys/v3d/pixp/pixp_v3d_drm.c);
$src{"src/gallium/frontends/wgl/stw_$_.c"} = 1 for qw(context device ext_context ext_extensionsstring ext_interop ext_pbuffer ext_pixelformat
    ext_rendertexture ext_swapinterval framebuffer getprocaddress image nopfuncs pixelformat st tls);
$inc{$_} = 1 for qw(src/gallium/frontends src/gallium/frontends/wgl src/gallium/winsys/sw src/gallium/winsys src/gallium/drivers
                    src/gallium/targets/wgl src/mapi src/mesa gen/src/mapi/glapi/gen);
mkdir $out;
open my $s, ">", "$out/SOURCES" or die; print $s "$_\n" for sort keys %src; close $s;
open my $i, ">", "$out/INCLUDES" or die; print $i "$_\n" for sort keys %inc; close $i;
# (of Windows: what Mesa's meson.build defines for a build with Microsoft C, and the choices of the port)
my %win = (_WINDOWS => 1, _WIN32_WINNT => "0x0501", WINVER => "0x0501", PIPE_SUBSYSTEM_WINDOWS_USER => 1, _USE_MATH_DEFINES => 1,
    NOMINMAX => 1, _CRT_SECURE_NO_WARNINGS => 1, _CRT_NONSTDC_NO_WARNINGS => 1, _ALLOW_KEYWORD_MACROS => 1, _HAS_EXCEPTIONS => 0,
    WIN32_LEAN_AND_MEAN => 1, _NO_CRT_STDIO_INLINE => 1, HAVE_STRUCT_TIMESPEC => 1, HAVE_TIMESPEC_GET => 1, WINDOWS_NO_FUTEX => 1,
    _GDI32_ => 1, BUILD_GL32 => 1, GALLIUM_SOFTPIPE => 1, GALLIUM_V3D => 1, WITH_XMLCONFIG => 0, MAPI_MODE_GLAPI => 1,
    MAPI_ABI_HEADER => '"shared-glapi/glapi_mapi_tmp.h"',
    NO_REGEX => 1, PACKAGE_VERSION => '"24.0.9"', PACKAGE_BUGREPORT => '"https://gitlab.freedesktop.org/mesa/mesa/-/issues"');
$def{$_} = $win{$_} for keys %win;
open my $h, ">", "$out/pixp_mesa.h" or die;
print $h "/* pixp_mesa.h: the configuration of Mesa for the ICD of PiXPSP1, written by tools/mesa-lists.pl from the\n   command lines of Mesa's own build (tools/mesa-gen.sh). Included ahead of every source. */\n";
print $h "#ifndef $_\n#define $_ $def{$_}\n#endif\n" for sort keys %def;
close $h;
printf "mesa-lists: %d sources, %d include directories, %d definitions\n", scalar keys %src, scalar keys %inc, scalar keys %def;
