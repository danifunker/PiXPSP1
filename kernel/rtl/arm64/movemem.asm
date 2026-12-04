;++
;
; Module Name:
;
;    movemem.asm
;
; Abstract:
;
;    This module implements the functions that compare, move, zero and fill
;    blocks of memory (the ARM64 analog of rtl\amd64\movemem.asm). The
;    processor reads and writes at any alignment, so that the blocks are
;    taken as they are, sixteen or eight bytes at a time and the rest by
;    bytes.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        TEXTAREA

;++
;
; SIZE_T
; RtlCompareMemory (
;    IN PVOID Source1,
;    IN PVOID Source2,
;    IN SIZE_T Length
;    )
;
; Routine Description:
;
;    This function compares two unaligned blocks of memory and returns the
;    number of bytes that compared equal.
;
; Arguments:
;
;    Source1 (x0) - Supplies a pointer to the first block of memory to
;       compare.
;
;    Source2 (x1) - Supplies a pointer to the second block of memory to
;       compare.
;
;    Length (x2) - Supplies the Length, in bytes, of the memory to be
;       compared.
;
; Return Value:
;
;    The number of bytes that compared equal is returned as the function
;    value. If all bytes compared equal, then the length of the orginal
;    block of memory is returned.
;
;--

        LEAF_ENTRY RtlCompareMemory
        mov     x8, #0                          ; number of bytes equal
RtlCompareMemoryQuad
        sub     x9, x2, x8                      ; bytes left
        cmp     x9, #8
        blo     RtlCompareMemoryByte            ; less than a quadword left
        ldr     x10, [x0, x8]
        ldr     x11, [x1, x8]
        cmp     x10, x11
        bne     RtlCompareMemoryByte            ; the difference is in this quadword
        add     x8, x8, #8
        b       RtlCompareMemoryQuad

RtlCompareMemoryByte
        cmp     x8, x2
        bhs     RtlCompareMemoryDone            ; no bytes left
        ldrb    w10, [x0, x8]
        ldrb    w11, [x1, x8]
        cmp     w10, w11
        bne     RtlCompareMemoryDone            ; bytes differ
        add     x8, x8, #1
        b       RtlCompareMemoryByte

RtlCompareMemoryDone
        mov     x0, x8
        ret
        LEAF_END RtlCompareMemory

;++
;
; SIZE_T
; RtlCompareMemoryUlong (
;    IN PVOID Source,
;    IN SIZE_T Length,
;    IN ULONG Pattern
;    )
;
; Routine Description:
;
;    This function compares a block of memory with a specified pattern
;    32-bits at a time.
;
;    N.B. The low two bits of the length are assumed to be zero and are
;         ignored.
;
; Arguments:
;
;    Source (x0) - Supplies a pointer to the block of memory to compare.
;
;    Length (x1) - Supplies the length, in bytes, of the memory to compare.
;
;    Pattern (w2) - Supplies the pattern to be compared against.
;
; Return Value:
;
;    The number of bytes that compared equal is returned as the function
;    value. If all bytes compared equal, then the length of the orginal
;    block of memory is returned.
;
;--

        LEAF_ENTRY RtlCompareMemoryUlong
        and     x1, x1, #0xfffffffffffffffc     ; whole longwords
        mov     x8, #0                          ; number of bytes equal
RtlCompareMemoryUlongNext
        cmp     x8, x1
        bhs     RtlCompareMemoryUlongDone
        ldr     w9, [x0, x8]
        cmp     w9, w2
        bne     RtlCompareMemoryUlongDone
        add     x8, x8, #4
        b       RtlCompareMemoryUlongNext

RtlCompareMemoryUlongDone
        mov     x0, x8
        ret
        LEAF_END RtlCompareMemoryUlong

;++
;
; VOID
; RtlMoveMemory (
;    OUT VOID UNALIGNED *Destination,
;    IN CONST VOID UNALIGNED * Sources,
;    IN SIZE_T Length
;    )
;
; Routine Description:
;
;    This function copies nonoverlapping or overlapping from one unaligned
;    buffer to another. RtlCopyMemory and its variants are the same function.
;
; Arguments:
;
;    Destination (x0) - Supplies a pointer to the destination buffer.
;
;    Sources (x1) - Supplies a pointer to the source buffer.
;
;    Length (x2) - Supplies the length, in bytes, of the copy operation.
;
; Return Value:
;
;    None.
;
;--

        LEAF_ENTRY RtlMoveMemory
        ALTERNATE_ENTRY RtlCopyMemory
        ALTERNATE_ENTRY RtlCopyMemoryNonTemporal
        ALTERNATE_ENTRY RtlCopyMemory32
        sub     x8, x0, x1                      ; distance from source to destination
        cmp     x8, x2
        blo     RtlMoveMemoryDown               ; the destination overlaps the source above it

;
; Move up: from the lowest address to the highest.
;

        mov     x8, x0
RtlMoveMemoryUp32
        cmp     x2, #32
        blo     RtlMoveMemoryUp8
        ldp     x9, x10, [x1], #16
        ldp     x11, x12, [x1], #16
        stp     x9, x10, [x8], #16
        stp     x11, x12, [x8], #16
        sub     x2, x2, #32
        b       RtlMoveMemoryUp32

RtlMoveMemoryUp8
        cmp     x2, #8
        blo     RtlMoveMemoryUp1
        ldr     x9, [x1], #8
        str     x9, [x8], #8
        sub     x2, x2, #8
        b       RtlMoveMemoryUp8

RtlMoveMemoryUp1
        cbz     x2, RtlMoveMemoryDone
        ldrb    w9, [x1], #1
        strb    w9, [x8], #1
        sub     x2, x2, #1
        b       RtlMoveMemoryUp1

;
; Move down: from the highest address to the lowest.
;

RtlMoveMemoryDown
        add     x1, x1, x2
        add     x8, x0, x2
RtlMoveMemoryDown32
        cmp     x2, #32
        blo     RtlMoveMemoryDown8
        ldp     x9, x10, [x1, #-16]!
        ldp     x11, x12, [x1, #-16]!
        stp     x9, x10, [x8, #-16]!
        stp     x11, x12, [x8, #-16]!
        sub     x2, x2, #32
        b       RtlMoveMemoryDown32

RtlMoveMemoryDown8
        cmp     x2, #8
        blo     RtlMoveMemoryDown1
        ldr     x9, [x1, #-8]!
        str     x9, [x8, #-8]!
        sub     x2, x2, #8
        b       RtlMoveMemoryDown8

RtlMoveMemoryDown1
        cbz     x2, RtlMoveMemoryDone
        ldrb    w9, [x1, #-1]!
        strb    w9, [x8, #-1]!
        sub     x2, x2, #1
        b       RtlMoveMemoryDown1

RtlMoveMemoryDone
        ret
        LEAF_END RtlMoveMemory

;++
;
; VOID
; RtlFillMemory (
;    IN VOID UNALIGNED *Destination,
;    IN SIZE_T Length,
;    IN UCHAR Fill
;    )
;
; VOID
; RtlZeroMemory (
;    IN VOID UNALIGNED *Destination,
;    IN SIZE_T Length
;    )
;
; Routine Description:
;
;    These functions fill a block of unaligned memory with a specified
;    byte, and with zero.
;
; Arguments:
;
;    Destination (x0) - Supplies a pointer to the memory to fill.
;
;    Length (x1) - Supplies the length, in bytes, of the memory to fill.
;
;    Fill (w2) - Supplies the value to fill memory with.
;
; Return Value:
;
;    None.
;
;--

        LEAF_ENTRY RtlZeroMemory
        mov     w2, #0
        ALTERNATE_ENTRY RtlFillMemory
        and     x2, x2, #0xff
        mov     x9, #0x0101010101010101
        mul     x2, x2, x9                      ; the byte in each byte of a quadword
        mov     x8, x0
RtlFillMemory16
        cmp     x1, #16
        blo     RtlFillMemory1
        stp     x2, x2, [x8], #16
        sub     x1, x1, #16
        b       RtlFillMemory16

RtlFillMemory1
        cbz     x1, RtlFillMemoryDone
        strb    w2, [x8], #1
        sub     x1, x1, #1
        b       RtlFillMemory1

RtlFillMemoryDone
        ret
        LEAF_END RtlZeroMemory

;++
;
; VOID
; RtlFillMemoryUlong (
;    OUT PVOID Destination,
;    IN SIZE_T Length,
;    IN ULONG Pattern
;    )
;
; VOID
; RtlFillMemoryUlonglong (
;    OUT PVOID Destination,
;    IN SIZE_T Length,
;    IN ULONGLONG Pattern
;    )
;
; Routine Description:
;
;    These functions fill a block of memory with a pattern of 32 bits and
;    of 64 bits.
;
;    N.B. The low bits of the length that are not a whole pattern are
;         ignored.
;
; Arguments:
;
;    Destination (x0) - Supplies a pointer to the memory to fill.
;
;    Length (x1) - Supplies the length, in bytes, of the memory to fill.
;
;    Pattern (x2) - Supplies the fill pattern.
;
; Return Value:
;
;    None.
;
;--

        LEAF_ENTRY RtlFillMemoryUlong
        lsr     x1, x1, #2                      ; number of longwords
        mov     x8, x0
RtlFillMemoryUlongNext
        cbz     x1, RtlFillMemoryUlongDone
        str     w2, [x8], #4
        sub     x1, x1, #1
        b       RtlFillMemoryUlongNext

RtlFillMemoryUlongDone
        ret
        LEAF_END RtlFillMemoryUlong

        LEAF_ENTRY RtlFillMemoryUlonglong
        lsr     x1, x1, #3                      ; number of quadwords
        mov     x8, x0
RtlFillMemoryUlonglongNext
        cbz     x1, RtlFillMemoryUlonglongDone
        str     x2, [x8], #8
        sub     x1, x1, #1
        b       RtlFillMemoryUlonglongNext

RtlFillMemoryUlonglongDone
        ret
        LEAF_END RtlFillMemoryUlonglong

;++
;
; VOID
; RtlPrefetchMemoryNonTemporal (
;    IN CONST PVOID Source,
;    IN SIZE_T Length
;    )
;
; Routine Description:
;
;    This function prefetches memory at Source, for Length bytes, into the
;    closest cache to the processor: one prefetch for each 64 bytes.
;
; Arguments:
;
;    Source (x0) - Supplies a pointer to the memory to be prefetched.
;
;    Length (x1) - Supplies the length, in bytes, of the operation.
;
; Return Value:
;
;    None.
;
;--

        LEAF_ENTRY RtlPrefetchMemoryNonTemporal
        add     x1, x0, x1                      ; end of the memory
        and     x0, x0, #0xffffffffffffffc0
RtlPrefetchMemoryNext
        cmp     x0, x1
        bhs     RtlPrefetchMemoryDone
        prfm    pldl1strm, [x0]
        add     x0, x0, #64
        b       RtlPrefetchMemoryNext

RtlPrefetchMemoryDone
        ret
        LEAF_END RtlPrefetchMemoryNonTemporal

        END
