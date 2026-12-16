; x86sup.asm: what the compiler of today calls in x86 code and the C run-time of the XP tree does not have.
; build/make-xplib.sh assembles it into a library that every x86 image (the x86 side of WOW64) is linked with.
;
; _ftol2_sse: a floating point number to an integer, truncated. The compiler calls it for a cast even with
; -arch:IA32; the run-time of XP has _ftol2 (fpw32\tran\i386\ftol2.asm), which does the same with the x87.

        .386
        .model  flat

        extrn   __ftol2:near

        .code

        public  __ftol2_sse
__ftol2_sse proc
        jmp     __ftol2
__ftol2_sse endp

        public  __ftol2_sse_excpt
__ftol2_sse_excpt proc
        jmp     __ftol2
__ftol2_sse_excpt endp

        end
