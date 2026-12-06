;++
;
; Module Name:
;
;    frnd.asm
;
; Abstract:
;
;    double _frnd(double x): x rounded to an integral value in the current
;    rounding mode (tran\arm\frnd.asm for AArch64, which has the instruction).
;
;--

#include "kxarm64.h"

        TEXTAREA

        LEAF_ENTRY _frnd
        frinti  d0, d0
        ret
        LEAF_END _frnd

        END
