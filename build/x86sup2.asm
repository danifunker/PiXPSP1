; x86sup2.asm: beside x86sup.asm, in the same library (an object of its own, so that an image takes only what
; it calls).
;
; _alloca_probe_16: what the compiler of today calls for _alloca: EAX bytes are wanted on the stack, and the new
; top of the stack is to be a multiple of 16. The size is raised by what the new top would be off by, and the
; run-time of XP (_chkstk, which probes the pages and moves ESP) does the rest.

        .386
        .model  flat

        extrn   __chkstk:near

        .code

        public  __alloca_probe_16
__alloca_probe_16 proc
        push    ecx
        lea     ecx, [esp+8]            ; ESP as it was at the call
        sub     ecx, eax                ; the top the plain size would give
        and     ecx, 15                 ; how far that is above a multiple of 16
        add     eax, ecx                ; that much more
        sbb     ecx, ecx                ; (a size that wrapped around: all ones, which _chkstk refuses)
        or      eax, ecx
        pop     ecx
        jmp     __chkstk
__alloca_probe_16 endp

        end
