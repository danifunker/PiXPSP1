# arch.sh: which processor this build mirror builds for (ARM64.md, "Build"). Sourced by the build scripts
# on the host, from the build directory, before they start a container.
#
# The mirror decides: <build>/work/RASPI is the 32-bit ARM build, <build>/work64/RASPI the ARM64 one. Both are
# copies of the same repository; each has its own obj. The scripts name /work/RASPI and obj/xp throughout,
# and stay as they are: the container of an ARM64 build gets the ARM64 mirror at /work, with PIXP_ARCH=arm64
# for msvc.sh (compiler, defines, the directories named after the machine), and the directories of the
# 32-bit mirror's parent that do not depend on the processor (the host tools, MFC's source).
#
# A mirror's obj may be a link to another disk: the container sees only /work, so the place the link names
# is mounted over it.
_AT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
_AW=$(dirname "$_AT")
case $(basename "$_AW") in work64) PIXP_ARCH=arm64 ;; *) PIXP_ARCH=arm ;; esac
export PIXP_ARCH
_A32=$(dirname "$_AW")/work
docker() {
    if [ "${1:-}" = run ]; then
        shift
        local m=() d a s t prev= root=
        # (where this run mounts the mirror, or the directory above it)
        for a; do
            if [ "$prev" = -v ]; then
                s=${a%%:*}; t=${a#*:}; t=${t%%:*}
                s=$(realpath -ms "$s" 2> /dev/null)
                if [ "$s" = "$_AW" ]; then root=$t; [ -L "$_AT/obj" ] && m+=(-v "$(readlink -f "$_AT/obj")":$t/RASPI/obj)
                elif [ "$s" = "$_AT" ]; then [ -L "$_AT/obj" ] && m+=(-v "$(readlink -f "$_AT/obj")":$t/obj); fi
            fi
            prev=$a
        done
        if [ "$PIXP_ARCH" = arm64 ] && [ "$root" = /work ]; then
            for d in sdkt tmpt vc6; do [ -d "$_A32/$d" ] && m+=(-v "$_A32/$d":/work/$d); done
            # (and the tools of the build itself, programs made by the 32-bit build: tools/host.sh)
            [ -d "$_A32/RASPI/obj/host" ] && m+=(-v "$(readlink -f "$_A32/RASPI/obj/host")":/work/RASPI/obj/host:ro)
            m+=(-e PIXP_ARCH=arm64)
        fi
        command docker run "${m[@]}" "$@"
    else
        command docker "$@"
    fi
}
