;++
;
; Module Name:
;
;    fpctrl.asm
;
; Abstract:
;
;    The floating point control and status of ARM64 for the run-time's math
;    (tran\arm\fpctrl.asm for AArch64). The C code above it works on one word
;    laid out as the FPSCR of the 32-bit state: AArch64 keeps the same bits in
;    two registers, the control (FPCR: trap enables, rounding, flush to zero)
;    and the status (FPSR: the cumulative flags), and the word is the two
;    together.
;
;    The internal control word of the transcendentals has the exception enable
;    bits inverted into masks (trans.h).
;
;--

#include "kxarm64.h"

#define ENABLES 0x1f00                          ; the IEEE exception trap enables
#define FLAGS 0x9f                              ; the cumulative exception flags
#define FZ 0x1000000                            ; flush to zero
#define CONTROL 0x07f79f00                      ; the bits of the word that are in the FPCR

        TEXTAREA

;
; unsigned int _get_fpscr(void): the control and the status as one word.
;

        LEAF_ENTRY _get_fpscr
        mrs     x0, FPCR
        mrs     x1, FPSR
        orr     w0, w0, w1
        ret
        LEAF_END _get_fpscr

;
; void _set_fpscr(unsigned int): the word's control bits and its status bits,
; each to its register.
;

        LEAF_ENTRY _set_fpscr
        mov     w1, #0x9f00                     ; CONTROL
        movk    w1, #0x07f7, lsl #16
        and     w2, w0, w1
        bic     w3, w0, w1
        msr     FPCR, x2
        msr     FPSR, x3
        ret
        LEAF_END _set_fpscr

;
; unsigned int _ctrlfp(unsigned int newctrl, unsigned int mask): sets the
; internal control word (masks, not enables) where the mask says and returns
; the old one.
;

        LEAF_ENTRY _ctrlfp
        mrs     x2, FPCR                        ; old control word
        eor     w2, w2, #ENABLES                ; inverse exception enable bits
        and     w0, w0, w1                      ; newctrl & mask
        bic     w3, w2, w1                      ; oldCw & ~mask
        orr     w3, w3, w0                      ; newctrl & mask | oldCw & ~mask
        eor     w3, w3, #ENABLES                ; inverse exception masks
        msr     FPCR, x3                        ; set new control word
        mov     w0, w2
        ret
        LEAF_END _ctrlfp

;
; unsigned int _statfp(void): the status flags.
;

        LEAF_ENTRY _statfp
        mrs     x0, FPSR
        ret
        LEAF_END _statfp

;
; unsigned int _clrfp(void): clears the status flags and returns the old ones.
;

        LEAF_ENTRY _clrfp
        mrs     x0, FPSR
        mov     w2, #FLAGS
        bic     w1, w0, w2
        msr     FPSR, x1
        ret
        LEAF_END _clrfp

;
; void _FPreset(void): the default control (nothing enabled, round to nearest),
; flush to zero kept as it is.
;

        LEAF_ENTRY _FPreset
        mrs     x0, FPCR
        and     w0, w0, #FZ
        msr     FPCR, x0
        ret
        LEAF_END _FPreset

;
; void _set_statfp(unsigned int): raises status flags.
;

        LEAF_ENTRY _set_statfp
        mrs     x1, FPSR
        orr     w1, w1, w0
        msr     FPSR, x1
        ret
        LEAF_END _set_statfp

        END
