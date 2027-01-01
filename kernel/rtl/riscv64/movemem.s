//
// movemem.s: the functions that compare, move, zero and fill memory
// (rtl\arm64\movemem.asm).
//
// A load or a store that is not aligned is allowed in RISC-V, but may be done
// by the firmware, in some hundreds of instructions. None is made here: where
// the source and the destination are aligned differently, each quadword
// written is put together from two that are read. What is read is always an
// aligned quadword with at least one byte of the source in it, so nothing is
// touched in a page that has none.
//

#include "ksriscv64.h"
#include "kxriscv64.h"

//
// SIZE_T RtlCompareMemory (IN PVOID Source1, IN PVOID Source2, IN SIZE_T Length);
//
//    Returns the number of bytes that are equal before the first that differs.
//

        LEAF_ENTRY RtlCompareMemory
        mv      t0, a0
        add     t1, a0, a2                      // end of the first source
        or      t2, a0, a1
        andi    t2, t2, 7
        bnez    t2, CompareByte                 // not both aligned
        andi    t2, a2, -8
        add     t2, a0, t2                      // end of its quadwords
CompareQuad:
        beq     t0, t2, CompareByte
        ld      t3, (t0)
        ld      t4, (a1)
        bne     t3, t4, CompareByte             // the difference is in this quadword
        addi    t0, t0, 8
        addi    a1, a1, 8
        j       CompareQuad

CompareByte:
        beq     t0, t1, CompareDone
        lbu     t3, (t0)
        lbu     t4, (a1)
        bne     t3, t4, CompareDone
        addi    t0, t0, 1
        addi    a1, a1, 1
        j       CompareByte

CompareDone:
        sub     a0, t0, a0
        ret
        LEAF_END RtlCompareMemory

//
// VOID RtlMoveMemory (OUT VOID UNALIGNED *Destination,
//                     IN CONST VOID UNALIGNED *Source, IN SIZE_T Length);
//
//    The blocks may overlap. RtlCopyMemory and its variants are the same
//    function.
//
//    a0 destination, a1 source, a2 bytes left.
//

        LEAF_ENTRY RtlMoveMemory
        ALTERNATE_ENTRY RtlCopyMemory
        ALTERNATE_ENTRY RtlCopyMemoryNonTemporal
        ALTERNATE_ENTRY RtlCopyMemory32
        li      a5, 16
        sub     t0, a0, a1
        bltu    t0, a2, MoveDown                // the destination begins in the source

//
// From the lowest address to the highest.
//

        bltu    a2, a5, MoveUpByte
MoveUpAlign:
        andi    t0, a0, 7
        beqz    t0, MoveUpAligned
        lbu     t1, (a1)
        sb      t1, (a0)
        addi    a0, a0, 1
        addi    a1, a1, 1
        addi    a2, a2, -1
        j       MoveUpAlign

MoveUpAligned:
        andi    t0, a1, 7
        bnez    t0, MoveUpShift
        li      a5, 32
MoveUp32:
        bltu    a2, a5, MoveUp8
        ld      t1, (a1)
        ld      t2, 8(a1)
        ld      t3, 16(a1)
        ld      t4, 24(a1)
        sd      t1, (a0)
        sd      t2, 8(a0)
        sd      t3, 16(a0)
        sd      t4, 24(a0)
        addi    a0, a0, 32
        addi    a1, a1, 32
        addi    a2, a2, -32
        j       MoveUp32

MoveUp8:
        li      a5, 8
MoveUp8Next:
        bltu    a2, a5, MoveUpByte
        ld      t1, (a1)
        sd      t1, (a0)
        addi    a0, a0, 8
        addi    a1, a1, 8
        addi    a2, a2, -8
        j       MoveUp8Next

MoveUpShift:
        slli    t5, t0, 3                       // bits of the first quadword before the source
        neg     t6, t5                          // 64 less those (a shift takes six bits)
        sub     a1, a1, t0
        ld      t1, (a1)
        li      a5, 8
MoveUpShiftNext:
        bltu    a2, a5, MoveUpShiftDone
        ld      t2, 8(a1)
        srl     t1, t1, t5
        sll     t3, t2, t6
        or      t1, t1, t3
        sd      t1, (a0)
        mv      t1, t2
        addi    a0, a0, 8
        addi    a1, a1, 8
        addi    a2, a2, -8
        j       MoveUpShiftNext

MoveUpShiftDone:
        add     a1, a1, t0
MoveUpByte:
        beqz    a2, MoveDone
        lbu     t1, (a1)
        sb      t1, (a0)
        addi    a0, a0, 1
        addi    a1, a1, 1
        addi    a2, a2, -1
        j       MoveUpByte

//
// From the highest address to the lowest: a0 and a1 are the ends.
//

MoveDown:
        add     a0, a0, a2
        add     a1, a1, a2
        bltu    a2, a5, MoveDownByte
MoveDownAlign:
        andi    t0, a0, 7
        beqz    t0, MoveDownAligned
        addi    a0, a0, -1
        addi    a1, a1, -1
        addi    a2, a2, -1
        lbu     t1, (a1)
        sb      t1, (a0)
        j       MoveDownAlign

MoveDownAligned:
        andi    t0, a1, 7
        bnez    t0, MoveDownShift
        li      a5, 32
MoveDown32:
        bltu    a2, a5, MoveDown8
        addi    a0, a0, -32
        addi    a1, a1, -32
        addi    a2, a2, -32
        ld      t1, 24(a1)
        ld      t2, 16(a1)
        ld      t3, 8(a1)
        ld      t4, (a1)
        sd      t1, 24(a0)
        sd      t2, 16(a0)
        sd      t3, 8(a0)
        sd      t4, (a0)
        j       MoveDown32

MoveDown8:
        li      a5, 8
MoveDown8Next:
        bltu    a2, a5, MoveDownByte
        addi    a0, a0, -8
        addi    a1, a1, -8
        addi    a2, a2, -8
        ld      t1, (a1)
        sd      t1, (a0)
        j       MoveDown8Next

MoveDownShift:
        slli    t5, t0, 3                       // bits of the last quadword in the source
        neg     t6, t5
        sub     a1, a1, t0
        ld      t1, (a1)
        li      a5, 8
MoveDownShiftNext:
        bltu    a2, a5, MoveDownShiftDone
        addi    a0, a0, -8
        addi    a1, a1, -8
        addi    a2, a2, -8
        ld      t2, (a1)
        sll     t1, t1, t6
        srl     t3, t2, t5
        or      t1, t1, t3
        sd      t1, (a0)
        mv      t1, t2
        j       MoveDownShiftNext

MoveDownShiftDone:
        add     a1, a1, t0
MoveDownByte:
        beqz    a2, MoveDone
        addi    a0, a0, -1
        addi    a1, a1, -1
        addi    a2, a2, -1
        lbu     t1, (a1)
        sb      t1, (a0)
        j       MoveDownByte

MoveDone:
        ret
        LEAF_END RtlMoveMemory

//
// VOID RtlZeroMemory (IN VOID UNALIGNED *Destination, IN SIZE_T Length);
// VOID RtlFillMemory (IN VOID UNALIGNED *Destination, IN SIZE_T Length, IN UCHAR Fill);
//

        LEAF_ENTRY RtlZeroMemory
        li      a2, 0
        ALTERNATE_ENTRY RtlFillMemory
        add     t0, a0, a1                      // end of the memory
        li      t1, 16
        bltu    a1, t1, FillByte
        andi    a2, a2, 0xff                    // the byte in each byte of a quadword
        slli    t1, a2, 8
        or      a2, a2, t1
        slli    t1, a2, 16
        or      a2, a2, t1
        slli    t1, a2, 32
        or      a2, a2, t1
FillAlign:
        andi    t1, a0, 7
        beqz    t1, FillAligned
        sb      a2, (a0)
        addi    a0, a0, 1
        j       FillAlign

FillAligned:
        addi    t1, t0, -32                     // the last address 32 bytes fit at
FillNext32:
        bltu    t1, a0, FillRest
        sd      a2, (a0)
        sd      a2, 8(a0)
        sd      a2, 16(a0)
        sd      a2, 24(a0)
        addi    a0, a0, 32
        j       FillNext32

FillRest:
        addi    t1, t0, -8
FillNext8:
        bltu    t1, a0, FillByte
        sd      a2, (a0)
        addi    a0, a0, 8
        j       FillNext8

FillByte:
        beq     a0, t0, FillDone
        sb      a2, (a0)
        addi    a0, a0, 1
        j       FillByte

FillDone:
        ret
        LEAF_END RtlZeroMemory

//
// VOID RtlFillMemoryUlong (OUT PVOID Destination, IN SIZE_T Length, IN ULONG Pattern);
// VOID RtlFillMemoryUlonglong (OUT PVOID Destination, IN SIZE_T Length, IN ULONGLONG Pattern);
//
//    The bytes of the length that are less than a pattern are left.
//

        LEAF_ENTRY RtlFillMemoryUlong
        andi    a1, a1, -4
        add     a1, a0, a1
FillUlongNext:
        beq     a0, a1, FillUlongDone
        sw      a2, (a0)
        addi    a0, a0, 4
        j       FillUlongNext

FillUlongDone:
        ret
        LEAF_END RtlFillMemoryUlong

        LEAF_ENTRY RtlFillMemoryUlonglong
        andi    a1, a1, -8
        add     a1, a0, a1
FillUlonglongNext:
        beq     a0, a1, FillUlonglongDone
        sd      a2, (a0)
        addi    a0, a0, 8
        j       FillUlonglongNext

FillUlonglongDone:
        ret
        LEAF_END RtlFillMemoryUlonglong

//
// VOID RtlPrefetchMemoryNonTemporal (IN CONST PVOID Source, IN SIZE_T Length);
//
//    A prefetch is an advice, which the instruction set here has no
//    instruction to give.
//

        LEAF_ENTRY RtlPrefetchMemoryNonTemporal
        ret
        LEAF_END RtlPrefetchMemoryNonTemporal
