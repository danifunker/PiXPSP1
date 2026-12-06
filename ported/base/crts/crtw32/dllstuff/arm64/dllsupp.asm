;++
;
; Module Name:
;
;    dllsupp.asm
;
; Abstract:
;
;    The symbols by which an object says it uses floating point (_fltused,
;    _ldused), for the import library of the C run-time DLL on ARM64, as
;    arm\dllsupp.asm.
;
;--

        AREA    |.data|, DATA, READWRITE, ALIGN=2

        EXPORT  _fltused
        EXPORT  _ldused

_fltused DCD    0x9876
_ldused DCD     0x9876

        END
