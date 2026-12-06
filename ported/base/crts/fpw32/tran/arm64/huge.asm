;++
;
; Module Name:
;
;    huge.asm
;
; Abstract:
;
;    _HUGE, the double that is plus infinity (tran\amd64\huge.asm).
;
;--

        AREA    |.data|, DATA, READWRITE, ALIGN=3

#if defined(CRTDLL) && defined(_NTSDK)
        EXPORT  _HUGE_dll
_HUGE_dll
#else
        EXPORT  _HUGE
_HUGE
#endif
        DCQ     0x7ff0000000000000

        END
