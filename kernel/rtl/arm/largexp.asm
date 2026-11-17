;++
;
; Module Name:
;
;    largexp.asm
;
; Abstract:
;
;    The exported names of the large integer routines of ntdll (ntdlldef.src,
;    which names them as rtl\i386\largeint.asm defines them): XP's ntrtl.h
;    defines these names inline, so the ARM routines are named with a leading
;    underscore (largeint.c), and these entries branch to them. (ntoskrnl
;    exports the routines by their names, init\armdef.src.)
;
;--

#include "kxarm.h"

        IMPORT  _RtlLargeIntegerAdd
        IMPORT  _RtlLargeIntegerSubtract
        IMPORT  _RtlLargeIntegerNegate
        IMPORT  _RtlLargeIntegerShiftLeft
        IMPORT  _RtlLargeIntegerShiftRight
        IMPORT  _RtlLargeIntegerArithmeticShift
        IMPORT  _RtlConvertLongToLargeInteger
        IMPORT  _RtlConvertUlongToLargeInteger

        TEXTAREA

        LEAF_ENTRY RtlLargeIntegerAdd
        b       _RtlLargeIntegerAdd
        LEAF_END RtlLargeIntegerAdd

        LEAF_ENTRY RtlLargeIntegerSubtract
        b       _RtlLargeIntegerSubtract
        LEAF_END RtlLargeIntegerSubtract

        LEAF_ENTRY RtlLargeIntegerNegate
        b       _RtlLargeIntegerNegate
        LEAF_END RtlLargeIntegerNegate

        LEAF_ENTRY RtlLargeIntegerShiftLeft
        b       _RtlLargeIntegerShiftLeft
        LEAF_END RtlLargeIntegerShiftLeft

        LEAF_ENTRY RtlLargeIntegerShiftRight
        b       _RtlLargeIntegerShiftRight
        LEAF_END RtlLargeIntegerShiftRight

        LEAF_ENTRY RtlLargeIntegerArithmeticShift
        b       _RtlLargeIntegerArithmeticShift
        LEAF_END RtlLargeIntegerArithmeticShift

        LEAF_ENTRY __RtlConvertLongToLargeInteger
        b       _RtlConvertLongToLargeInteger
        LEAF_END __RtlConvertLongToLargeInteger

        LEAF_ENTRY __RtlConvertUlongToLargeInteger
        b       _RtlConvertUlongToLargeInteger
        LEAF_END __RtlConvertUlongToLargeInteger

        END
