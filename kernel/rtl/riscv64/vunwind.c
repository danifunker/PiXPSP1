/*++

Module Name:

    vunwind.c

Abstract:

    The virtual unwind of RISC-V 64: RtlVirtualUnwind undoes the effect of
    the prologue of a function on a context record, from the function table
    entry (.pdata) and the unwind data (.xdata) that clang and its assembler
    make for riscv64-pc-windows-msvc. The dispatch of exceptions and the
    unwind of frames (exdsptch.c, AMD64's) are built on it.

    The form of the data is ARM64's (rtl\arm64\vunwind.c) with these
    differences:

        instructions have two or four bytes, so lengths and offsets in the
            data are in units of two bytes, and each unwind code says how
            many bytes of code it stands for;
        the stack pointer is changed by one instruction and registers are
            stored by others, one register each: no code does both;
        an epilogue ends with a code that counts the return instruction
            (end_ret), and one may share the codes of the prologue.

    A function table entry either names an unwind data record or holds the
    unwind data itself, packed, for a function of canonical form. A packed
    entry is expanded here to the unwind codes of its prologue and of its
    epilogue, so that one interpreter of unwind codes serves both.

--*/

#include "ntrtlp.h"

//
// Define the fields of the header of an unwind data record, of an epilogue
// scope, and of a packed function table entry.
//

#define XDATA_FUNCTION_LENGTH(Header) ((Header) & 0x3ffff)
#define XDATA_VERSION(Header) (((Header) >> 18) & 3)
#define XDATA_HANDLER(Header) (((Header) >> 20) & 1)
#define XDATA_SINGLE_EPILOG(Header) (((Header) >> 21) & 1)
#define XDATA_EPILOG_COUNT(Header) (((Header) >> 22) & 0x1f)
#define XDATA_CODE_WORDS(Header) (((Header) >> 27) & 0x1f)

#define XDATA_EXTENDED_EPILOG_COUNT(Word) ((Word) & 0xffff)
#define XDATA_EXTENDED_CODE_WORDS(Word) (((Word) >> 16) & 0xff)

#define EPILOG_START_OFFSET(Scope) ((Scope) & 0x3ffff)
#define EPILOG_START_INDEX(Scope) ((Scope) >> 22)

#define PDATA_FLAG(Data) ((Data) & 3)
#define PDATA_FUNCTION_LENGTH(Data) (((Data) >> 2) & 0xfff)
#define PDATA_REGI(Data) (((Data) >> 14) & 0xf)
#define PDATA_REGF(Data) (((Data) >> 18) & 0xf)
#define PDATA_H(Data) (((Data) >> 22) & 1)
#define PDATA_CR(Data) (((Data) >> 23) & 3)
#define PDATA_FRAME_SIZE(Data) (((Data) >> 25) & 0x7f)

#define PDATA_FLAG_XDATA 0
#define PDATA_FLAG_PACKED 1
#define PDATA_FLAG_PACKED_FRAGMENT 2

#define PDATA_CR_LEAF 0
#define PDATA_CR_SAVE_RA 1
#define PDATA_CR_CHAINED_SHADOW 2
#define PDATA_CR_CHAINED 3

//
// Define the unwind codes. A code with _C stands for an instruction of two
// bytes, and the same code without it for one of four.
//

#define UWC_ALLOC_S_C 0x00                  // 0x00 - 0x1f: 16 * (n + 1)
#define UWC_ALLOC_S 0x20                    // 0x20 - 0x3f: 16 * (n + 1)
#define UWC_SAVE_REG_C 0x40                 // 0x40 - 0x4c, offset / 8
#define UWC_SAVE_REG 0x50                   // 0x50 - 0x5c, offset / 8
#define UWC_SAVE_FREG_C 0x60                // 0x60 - 0x6b, offset / 8
#define UWC_SAVE_FREG 0x70                  // 0x70 - 0x7b, offset / 8
#define UWC_ALLOC_M 0x80                    // 0x80 - 0x8f, size / 16
#define UWC_ADD_FP 0x90                     // 0x90 - 0x9f, offset / 8
#define UWC_SET_FP_C 0xa0
#define UWC_SET_FP 0xa1
#define UWC_SAVE_NEXT_C 0xa2
#define UWC_SAVE_NEXT 0xa3
#define UWC_SAVE_REG_FAR 0xa4
#define UWC_ALLOC_L 0xa5
#define UWC_ALLOC_CHKSTK 0xa6
#define UWC_SSPUSH_RA 0xa8
#define UWC_SSPUSH_RA_C 0xa9
#define UWC_LPAD 0xaa
#define UWC_ALLOC_V 0xac
#define UWC_SAVE_VREG 0xad
#define UWC_TRAP_FRAME 0xe0
#define UWC_MACHINE_FRAME 0xe1
#define UWC_CONTEXT 0xe2
#define UWC_NOP_C 0xe3
#define UWC_NOP 0xe4
#define UWC_END 0xe5
#define UWC_END_CHAIN 0xe6
#define UWC_CLEAR_UNWOUND_TO_CALL 0xe7
#define UWC_END_RET_C 0xe8
#define UWC_END_RET 0xe9

//
// The system's own code, which no compiler writes: the function was called
// with its return address in t0 (__chkstk, in the prologue of its caller),
// so that ra is still the caller's. See T0_LEAF_ENTRY in kxriscv64.h.
//

#define UWC_RETURN_T0 0xf0

#define UNWIND_CODE_IS_END(Code) \
    (((Code) == UWC_END) || ((Code) == UWC_END_CHAIN) || \
     ((Code) == UWC_END_RET_C) || ((Code) == UWC_END_RET))

//
// Define the numbers of the registers the unwind data names: 0 is ra, 1 is
// fp, and 2 to 12 are s1 to s11; for the floating registers 0 to 11 are fs0
// to fs11.
//

#define UNWIND_INTEGER_REGISTERS 13
#define UNWIND_FLOATING_REGISTERS 12

static const UCHAR RtlpUnwindInteger[UNWIND_INTEGER_REGISTERS] = {
    1, 8, 9, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27
};

static const UCHAR RtlpUnwindFloating[UNWIND_FLOATING_REGISTERS] = {
    8, 9, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27
};

//
// The most frames of parents a chain of unwind data records may have.
//

#define UNWIND_CHAIN_LIMIT 32

//
// The size of the buffers for the unwind codes of a packed entry: an
// allocation (2), 23 saves (2 each), eight home stores, the frame pointer
// (2), the shadow stack and the end.
//

#define PACKED_CODES 64

static
ULONG
RtlpUnwindCodeLength (
    IN UCHAR Code
    )

/*++

Routine Description:

    This function returns the length of an unwind code.

Arguments:

    Code - Supplies the first byte of the code.

Return Value:

    The length in bytes.

--*/

{

    if (Code < UWC_SAVE_REG_C) {
        return 1;
    }

    if (Code < UWC_SET_FP_C) {
        return 2;
    }

    switch (Code) {
    case UWC_SAVE_REG_FAR:
    case UWC_ALLOC_L:
    case UWC_ALLOC_CHKSTK:
        return 4;

    case UWC_SAVE_VREG:
        return 3;

    case UWC_ALLOC_V:
        return 2;

    default:
        return 1;
    }
}

static
ULONG
RtlpUnwindCodeSize (
    IN PUCHAR Code,
    IN BOOLEAN Prolog
    )

/*++

Routine Description:

    This function returns the size of the instructions an unwind code stands
    for.

Arguments:

    Code - Supplies the address of the code.

    Prolog - Supplies whether the code is read as one of a prologue: the
        codes that end an epilogue stand for its return instruction there,
        and for nothing when a prologue shares them.

Return Value:

    The size in bytes.

--*/

{

    UCHAR Byte;

    Byte = *Code;
    if (Byte < 0x20) {
        return 2;
    }

    if (Byte < 0x40) {
        return 4;
    }

    if (Byte < UWC_ALLOC_M) {
        return (Byte & 0x10) != 0 ? 4 : 2;
    }

    if (Byte < UWC_SET_FP_C) {
        return (Byte & 0x08) != 0 ? 8 : 4;
    }

    switch (Byte) {
    case UWC_SET_FP_C:
    case UWC_SAVE_NEXT_C:
    case UWC_SSPUSH_RA_C:
    case UWC_NOP_C:
        return 2;

    case UWC_SAVE_REG_FAR:
        return (Code[1] & 0x80) != 0 ? 12 : 8;

    case UWC_ALLOC_L:
        return 8;

    case UWC_LPAD:
        return Prolog ? 4 : 0;

    case UWC_END_RET_C:
        return Prolog ? 0 : 2;

    case UWC_END_RET:
        return Prolog ? 0 : 4;

    case UWC_TRAP_FRAME:
    case UWC_MACHINE_FRAME:
    case UWC_CONTEXT:
    case UWC_RETURN_T0:
    case UWC_END:
    case UWC_END_CHAIN:
    case UWC_CLEAR_UNWOUND_TO_CALL:
        return 0;

    default:
        return 4;
    }
}

static
ULONG
RtlpScopeSize (
    IN PUCHAR Code,
    IN PUCHAR CodeEnd,
    IN BOOLEAN Prolog
    )

/*++

Routine Description:

    This function computes the size of the instructions that the unwind codes
    of a scope describe, the code that ends the scope included.

Arguments:

    Code - Supplies the address of the first unwind code of the scope.

    CodeEnd - Supplies the address of the end of the unwind codes.

    Prolog - Supplies whether the scope is a prologue.

Return Value:

    The size in bytes.

--*/

{

    ULONG Size;

    Size = 0;
    while ((Code < CodeEnd) && ((Code + RtlpUnwindCodeLength(*Code)) <= CodeEnd)) {
        Size += RtlpUnwindCodeSize(Code, Prolog);
        if (UNWIND_CODE_IS_END(*Code)) {
            break;
        }

        Code += RtlpUnwindCodeLength(*Code);
    }

    return Size;
}

ULONG
RtlpFunctionEnd (
    IN PRUNTIME_FUNCTION FunctionEntry,
    IN ULONG64 ImageBase
    )

/*++

Routine Description:

    This function returns the end address of a function, relative to the
    base of its image, from its function table entry: the length of the
    function is in the entry itself when the unwind data is packed, and in
    the header of its unwind data record otherwise.

Arguments:

    FunctionEntry - Supplies the address of the function table entry.

    ImageBase - Supplies the base address of the image of the function.

Return Value:

    The image relative address of the end of the function.

--*/

{

    ULONG Length;
    ULONG UnwindData;

    UnwindData = FunctionEntry->UnwindData;
    switch (PDATA_FLAG(UnwindData)) {
    case PDATA_FLAG_XDATA:
        Length = XDATA_FUNCTION_LENGTH(*(PULONG)(ImageBase + UnwindData));
        break;

    case PDATA_FLAG_PACKED:
    case PDATA_FLAG_PACKED_FRAGMENT:
        Length = PDATA_FUNCTION_LENGTH(UnwindData);
        break;

    default:
        Length = 1;
        break;
    }

    return FunctionEntry->BeginAddress + (Length * 2);
}

static
BOOLEAN
RtlpRestoreRegister (
    IN OUT PCONTEXT ContextRecord,
    IN OUT PKNONVOLATILE_CONTEXT_POINTERS ContextPointers OPTIONAL,
    IN BOOLEAN Floating,
    IN ULONG Number,
    IN ULONG64 Address
    )

/*++

Routine Description:

    This function restores a register of a context record from the stack, and
    records where it was saved.

Arguments:

    ContextRecord - Supplies the address of the context record.

    ContextPointers - Supplies an optional pointer to a context pointers
        record.

    Floating - Supplies whether the register is a floating register.

    Number - Supplies the number of the register in the unwind data.

    Address - Supplies the address of the stack slot.

Return Value:

    FALSE is returned when there is no such register, and TRUE otherwise.

--*/

{

    if (Floating != FALSE) {
        if (Number >= UNWIND_FLOATING_REGISTERS) {
            return FALSE;
        }

        ContextRecord->F[RtlpUnwindFloating[Number]] = *(PULONG64)Address;
        if (ARGUMENT_PRESENT(ContextPointers)) {
            ContextPointers->FloatingContext[Number] = (PULONG64)Address;
        }

    } else {
        if (Number >= UNWIND_INTEGER_REGISTERS) {
            return FALSE;
        }

        ContextRecord->X[RtlpUnwindInteger[Number]] = *(PULONG64)Address;
        if (ARGUMENT_PRESENT(ContextPointers)) {
            ContextPointers->IntegerContext[Number] = (PULONG64)Address;
        }
    }

    return TRUE;
}

static
BOOLEAN
RtlpExecuteUnwindCodes (
    IN PUCHAR Code,
    IN PUCHAR CodeEnd,
    IN ULONG Skip,
    IN BOOLEAN Prolog,
    IN OUT PCONTEXT ContextRecord,
    IN OUT PKNONVOLATILE_CONTEXT_POINTERS ContextPointers OPTIONAL,
    OUT PBOOLEAN PcFromRa,
    OUT PULONG64 TrapStack,
    OUT PBOOLEAN Chained
    )

/*++

Routine Description:

    This function executes unwind codes on a context record, up to the code
    that ends the function: each code undoes the instruction of a prologue
    that it describes.

Arguments:

    Code - Supplies the address of the first unwind code.

    CodeEnd - Supplies the address of the end of the unwind codes.

    Skip - Supplies the size in bytes of the instructions whose codes are
        skipped before any is executed: in a prologue those not executed
        yet, in an epilogue those already executed.

    Prolog - Supplies whether the codes are those of a prologue.

    ContextRecord - Supplies the address of the context record.

    ContextPointers - Supplies an optional pointer to a context pointers
        record.

    PcFromRa - Supplies a pointer to a variable that is cleared when the
        codes gave the context its program counter (the frame of a trap or
        a context record), and the return address is not in ra.

    TrapStack - Supplies a pointer to a variable that receives the address of
        the frame of a trap or of a machine frame, if the codes name one, and
        is not written otherwise.

    Chained - Supplies a pointer to a variable that receives whether the
        codes ended with that of a chained scope.

Return Value:

    FALSE is returned for an unwind code that is not known, and TRUE
    otherwise.

--*/

{

    UCHAR Byte;
    ULONG Flags;
    ULONG Index;
    ULONG Length;
    ULONG Next;
    ULONG Number;
    ULONG64 Offset;
    PCONTEXT SavedContext;
    ULONG Size;
    PKTRAP_FRAME TrapFrame;
    ULONG64 Value;

    *Chained = FALSE;

    //
    // Skip the codes of the instructions that are not to be undone.
    //
    // An instruction of a prologue at which control left was not executed.
    // A code may stand for several instructions, of which the last has the
    // effect: in a prologue it is skipped when control left at any of them,
    // in an epilogue only when all were executed.
    //

    while ((Skip != 0) && (Code < CodeEnd) && !UNWIND_CODE_IS_END(*Code)) {
        Size = RtlpUnwindCodeSize(Code, Prolog);
        if (Size > Skip) {
            if (Prolog == FALSE) {
                break;
            }

            Size = Skip;
        }

        Skip -= Size;
        Code += RtlpUnwindCodeLength(*Code);
    }

    //
    // Execute codes. A "save next" code comes before the save that it
    // continues (the codes are in the order that undoes the prologue): such
    // codes are counted, and the registers they stand for are restored with
    // that save.
    //

    Next = 0;
    while (Code < CodeEnd) {
        Byte = Code[0];
        Length = RtlpUnwindCodeLength(Byte);
        if ((Code + Length) > CodeEnd) {
            return FALSE;
        }

        if (Byte < UWC_SAVE_REG_C) {

            //
            // alloc_s: addi sp, sp, -((n + 1) * 16)
            //

            ContextRecord->Sp += 16 * ((Byte & 0x1f) + 1);

        } else if (Byte < UWC_ALLOC_M) {

            //
            // save_reg, save_freg: sd reg, (z * 8)(sp)
            //

            Offset = 8 * (ULONG64)Code[1];
            for (Number = Byte & 0xf; ; Number += 1) {
                if (RtlpRestoreRegister(ContextRecord,
                                        ContextPointers,
                                        (BOOLEAN)((Byte & 0x20) != 0),
                                        Number,
                                        ContextRecord->Sp + Offset) == FALSE) {

                    return FALSE;
                }

                if (Next == 0) {
                    break;
                }

                Next -= 1;
                Offset += 8;
            }

        } else if (Byte < UWC_ADD_FP) {

            //
            // alloc_m: addi sp, sp, -(x * 16), or the same by two
            // instructions.
            //

            ContextRecord->Sp += 16 * (((ULONG64)(Byte & 7) << 8) | Code[1]);

        } else if (Byte < UWC_SET_FP_C) {

            //
            // add_fp: addi fp, sp, (x * 8), or the same by two instructions.
            //

            ContextRecord->Sp =
                ContextRecord->Fp - (8 * (((ULONG64)(Byte & 7) << 8) | Code[1]));

        } else {
            switch (Byte) {

                //
                // set_fp: mv fp, sp
                //

            case UWC_SET_FP_C:
            case UWC_SET_FP:
                ContextRecord->Sp = ContextRecord->Fp;
                break;

                //
                // save_next: the register after the one the following code
                // saves, in the slot after its slot.
                //

            case UWC_SAVE_NEXT_C:
            case UWC_SAVE_NEXT:
                Next += 1;
                break;

                //
                // save_reg_far: a register at an offset that the store
                // instruction cannot hold.
                //

            case UWC_SAVE_REG_FAR:
                Offset = 8 * (((ULONG64)Code[3] << 8) | Code[2]);
                if (RtlpRestoreRegister(ContextRecord,
                                        ContextPointers,
                                        (BOOLEAN)((Code[1] & 0x40) != 0),
                                        Code[1] & 0x1f,
                                        ContextRecord->Sp + Offset) == FALSE) {

                    return FALSE;
                }

                break;

                //
                // alloc_l, alloc_chkstk: a large allocation.
                //

            case UWC_ALLOC_L:
            case UWC_ALLOC_CHKSTK:
                ContextRecord->Sp +=
                    16 * (((ULONG64)Code[3] << 16) | ((ULONG64)Code[2] << 8) | Code[1]);

                break;

                //
                // An instruction of the prologue that needs no undoing: the
                // system has no shadow stacks and no landing pads.
                //

            case UWC_NOP_C:
            case UWC_NOP:
            case UWC_SSPUSH_RA:
            case UWC_SSPUSH_RA_C:
            case UWC_LPAD:
                break;

                //
                // The end of the unwind codes of the function. The return
                // instruction of an epilogue has no effect to undo.
                //

            case UWC_END:
            case UWC_END_RET_C:
            case UWC_END_RET:
                return TRUE;

                //
                // The end of the codes of a part of a function whose
                // prologue is that of its parent.
                //

            case UWC_END_CHAIN:
                *Chained = TRUE;
                return TRUE;

                //
                // The stack pointer is the address of a trap frame: the
                // state of the interrupted code is the trap frame's. The
                // nonvolatile registers are those of the context as it is.
                //

            case UWC_TRAP_FRAME:
                TrapFrame = (PKTRAP_FRAME)ContextRecord->Sp;
                *TrapStack = ContextRecord->Sp;
                ContextRecord->Pc = TrapFrame->Pc;
                ContextRecord->Ra = TrapFrame->Ra;
                ContextRecord->Gp = TrapFrame->Gp;
                ContextRecord->Tp = TrapFrame->Tp;
                ContextRecord->T0 = TrapFrame->T0;
                ContextRecord->T1 = TrapFrame->T1;
                ContextRecord->T2 = TrapFrame->T2;
                ContextRecord->Fp = TrapFrame->Fp;
                ContextRecord->T3 = TrapFrame->T3;
                ContextRecord->T4 = TrapFrame->T4;
                ContextRecord->T5 = TrapFrame->T5;
                ContextRecord->T6 = TrapFrame->T6;
                RtlCopyMemory(&ContextRecord->A0,
                              &TrapFrame->A0,
                              8 * sizeof(ULONG64));

                RtlCopyMemory(&ContextRecord->F[0],
                              &TrapFrame->F[0],
                              sizeof(TrapFrame->F));

                ContextRecord->Fcsr = TrapFrame->Fcsr;
                ContextRecord->Sp = TrapFrame->Sp;
                ContextRecord->ContextFlags &= ~CONTEXT_UNWOUND_TO_CALL;
                *PcFromRa = FALSE;
                break;

                //
                // The stack pointer is the address of a machine frame: the
                // stack pointer and the program counter of the interrupted
                // code.
                //

            case UWC_MACHINE_FRAME:
                Value = ContextRecord->Sp;
                *TrapStack = Value;
                ContextRecord->Pc = ((PULONG64)Value)[1];
                ContextRecord->Sp = ((PULONG64)Value)[0];
                ContextRecord->ContextFlags &= ~CONTEXT_UNWOUND_TO_CALL;
                *PcFromRa = FALSE;
                break;

                //
                // The stack pointer is the address of a context record.
                //

            case UWC_CONTEXT:
                SavedContext = (PCONTEXT)ContextRecord->Sp;
                Flags = ContextRecord->ContextFlags & ~CONTEXT_UNWOUND_TO_CALL;
                Flags |= SavedContext->ContextFlags & CONTEXT_UNWOUND_TO_CALL;
                if (ARGUMENT_PRESENT(ContextPointers)) {
                    for (Index = 0; Index < UNWIND_INTEGER_REGISTERS; Index += 1) {
                        ContextPointers->IntegerContext[Index] =
                            &SavedContext->X[RtlpUnwindInteger[Index]];
                    }

                    for (Index = 0; Index < UNWIND_FLOATING_REGISTERS; Index += 1) {
                        ContextPointers->FloatingContext[Index] =
                            &SavedContext->F[RtlpUnwindFloating[Index]];
                    }
                }

                RtlCopyMemory(ContextRecord, SavedContext, sizeof(CONTEXT));
                ContextRecord->ContextFlags = Flags;
                *PcFromRa = FALSE;
                break;

                //
                // The caller goes on at t0. It is most likely in its
                // prologue, whose codes are matched with the exact address.
                //

            case UWC_RETURN_T0:
                ContextRecord->Pc = ContextRecord->T0;
                ContextRecord->ContextFlags &= ~CONTEXT_UNWOUND_TO_CALL;
                *PcFromRa = FALSE;
                break;

            case UWC_CLEAR_UNWOUND_TO_CALL:
                ContextRecord->ContextFlags &= ~CONTEXT_UNWOUND_TO_CALL;
                break;

                //
                // An unwind code of the vector extension, which nothing in
                // the system uses, or a reserved one.
                //

            default:
                return FALSE;
            }
        }

        Code += Length;
    }

    //
    // The codes fill whole words: there need not be one that ends them.
    //

    return TRUE;
}

static
ULONG
RtlpExpandPackedUnwindData (
    IN ULONG UnwindData,
    OUT PUCHAR Prolog,
    OUT PULONG EpilogLength,
    OUT PUCHAR Epilog
    )

/*++

Routine Description:

    This function writes the unwind codes of the prologue and of the
    epilogue of a function whose unwind data is packed into its function
    table entry. Such a function has a canonical prologue, in this order:

        the push of the return address on the shadow stack (CR = 2);
        the allocation of the frame;
        the saves of fs0 to fs(RegF - 1), of s1 to s(RegI), of fp when the
            function is chained (CR = 2, 3) and of ra (CR = 1, 2, 3), at
            ascending addresses up to the home area or the top of the frame;
        eight stores that home the argument registers (H = 1);
        the frame pointer when the function is chained.

    Each instruction has its shortest form. The codes are written in the
    order that undoes the prologue. The epilogue has the same without the
    frame pointer and the home stores, and with the return instruction.

Arguments:

    UnwindData - Supplies the packed unwind data.

    Prolog - Supplies a buffer that receives the codes of the prologue
        (PACKED_CODES bytes).

    EpilogLength - Supplies a pointer to a variable that receives the length
        in bytes of the codes of the epilogue.

    Epilog - Supplies a buffer that receives the codes of the epilogue.

Return Value:

    The length in bytes of the codes of the prologue.

--*/

{

    ULONG Cr;
    ULONG E;
    ULONG FrameSize;
    ULONG Homes;
    ULONG Index;
    ULONG Offset;
    ULONG P;
    ULONG RegF;
    ULONG RegI;
    ULONG Top;

    //
    // Each code is written to both: what differs is written apart.
    //

#define BOTH1(x) { Prolog[P++] = (UCHAR)(x); Epilog[E++] = (UCHAR)(x); }
#define BOTH2(x, y) { BOTH1(x); BOTH1(y); }
#define SAVE(Code, CodeC, Number, Offset) \
    BOTH2(((Offset) <= 504 ? (CodeC) : (Code)) | (Number), (Offset) / 8)

    P = 0;
    E = 0;
    RegF = PDATA_REGF(UnwindData);
    RegI = PDATA_REGI(UnwindData);
    Cr = PDATA_CR(UnwindData);
    Homes = PDATA_H(UnwindData);
    FrameSize = PDATA_FRAME_SIZE(UnwindData) * 16;
    Top = FrameSize - (64 * Homes);

    //
    // The fields have room for more registers than there are: an entry that
    // names them is not one of the compiler's.
    //

    if (RegF > UNWIND_FLOATING_REGISTERS) {
        RegF = UNWIND_FLOATING_REGISTERS;
    }

    if (RegI > (UNWIND_INTEGER_REGISTERS - 2)) {
        RegI = UNWIND_INTEGER_REGISTERS - 2;
    }

    //
    // The frame pointer, and the home stores of a0 to a7.
    //

    if (Cr >= PDATA_CR_CHAINED_SHADOW) {
        if (Top == 16) {
            Prolog[P++] = UWC_SET_FP_C;

        } else {
            Prolog[P++] = (UCHAR)(UWC_ADD_FP | (((Top - 16) / 8) >> 8));
            Prolog[P++] = (UCHAR)((Top - 16) / 8);
        }
    }

    if (Homes != 0) {
        for (Index = 8; Index != 0; Index -= 1) {
            Prolog[P++] = (Top + (8 * (Index - 1))) <= 504 ? UWC_NOP_C : UWC_NOP;
        }
    }

    //
    // The saves, the last first.
    //

    Offset = Top;
    if (Cr != PDATA_CR_LEAF) {
        Offset -= 8;
        SAVE(UWC_SAVE_REG, UWC_SAVE_REG_C, 0, Offset);
    }

    if (Cr >= PDATA_CR_CHAINED_SHADOW) {
        Offset -= 8;
        SAVE(UWC_SAVE_REG, UWC_SAVE_REG_C, 1, Offset);
    }

    for (Index = RegI; Index != 0; Index -= 1) {
        Offset -= 8;
        SAVE(UWC_SAVE_REG, UWC_SAVE_REG_C, Index + 1, Offset);
    }

    for (Index = RegF; Index != 0; Index -= 1) {
        Offset -= 8;
        SAVE(UWC_SAVE_FREG, UWC_SAVE_FREG_C, Index - 1, Offset);
    }

    //
    // The allocation. The short form reaches 512 bytes down and 496 up.
    //

    if (FrameSize != 0) {
        if (FrameSize <= 496) {
            BOTH1(UWC_ALLOC_S_C | ((FrameSize / 16) - 1));

        } else if (FrameSize == 512) {
            Prolog[P++] = UWC_ALLOC_S_C | ((512 / 16) - 1);
            Epilog[E++] = UWC_ALLOC_S | ((512 / 16) - 1);

        } else {
            BOTH2(UWC_ALLOC_M | ((FrameSize / 16) >> 8), FrameSize / 16);
        }
    }

    if (Cr == PDATA_CR_CHAINED_SHADOW) {
        BOTH1(UWC_SSPUSH_RA_C);
    }

    Prolog[P++] = UWC_END;
    Epilog[E++] = UWC_END_RET_C;

#undef BOTH1
#undef BOTH2
#undef SAVE

    *EpilogLength = E;
    return P;
}

PEXCEPTION_ROUTINE
RtlVirtualUnwind (
    IN ULONG HandlerType,
    IN ULONG64 ImageBase,
    IN ULONG64 ControlPc,
    IN PRUNTIME_FUNCTION FunctionEntry,
    IN OUT PCONTEXT ContextRecord,
    OUT PVOID *HandlerData,
    OUT PULONG64 EstablisherFrame,
    IN OUT PKNONVOLATILE_CONTEXT_POINTERS ContextPointers OPTIONAL
    )

/*++

Routine Description:

    This function virtually unwinds the specified function by executing its
    prologue code backward or its epilogue code forward.

    If a context pointers record is specified, then the address where each
    nonvolatile register is restored from is recorded in the appropriate
    element of the context pointers record.

Arguments:

    HandlerType - Supplies the handler type expected for the virtual unwind.
        This may be either an exception or an unwind handler; with no
        handler type (UNW_FLAG_NHANDLER) no handler is returned.

    ImageBase - Supplies the base address of the image that contains the
        function being unwound.

    ControlPc - Supplies the address where control left the specified
        function.

    FunctionEntry - Supplies the address of the function table entry for the
        specified function.

    ContextRecord - Supplies the address of a context record.

    HandlerData - Supplies a pointer to a variable that receives a pointer
        the the language handler data.

    EstablisherFrame - Supplies a pointer to a variable that receives the
        the establisher frame pointer value: the stack pointer of the
        function at its entry, which is the stack pointer of its caller. Of a
        function that a trap entered it is the address of the trap frame: the
        stack pointer of the trapped code may be that of user mode.

    ContextPointers - Supplies an optional pointer to a context pointers
        record.

Return Value:

    If control did not leave the specified function in either the prologue
    or an epilogue and a handler of the proper type is associated with the
    function, then the address of the language specific exception handler
    is returned. Otherwise, NULL is returned.

--*/

{

    BOOLEAN Chained;
    PUCHAR Code;
    PUCHAR CodeEnd;
    ULONG CodeWords;
    ULONG Depth;
    UCHAR EpilogCodes[PACKED_CODES];
    ULONG EpilogCount;
    ULONG EpilogLength;
    ULONG FunctionSize;
    PEXCEPTION_ROUTINE Handler;
    ULONG Header;
    ULONG Index;
    BOOLEAN InProlog;
    ULONG Offset;
    BOOLEAN PcFromRa;
    ULONG64 TrapStack;
    UCHAR PrologCodes[PACKED_CODES];
    ULONG PrologLength;
    ULONG Scope;
    PULONG Scopes;
    ULONG ScopeSize;
    ULONG ScopeStart;
    ULONG Skip;
    BOOLEAN Success;
    ULONG UnwindData;
    PULONG Xdata;

    Handler = NULL;
    *HandlerData = NULL;
    PcFromRa = TRUE;
    TrapStack = 0;

    //
    // Compute the offset at which control left the function.
    //

    Offset = (ULONG)(ControlPc - (ImageBase + FunctionEntry->BeginAddress));
    for (Depth = 0; ; Depth += 1) {
        UnwindData = FunctionEntry->UnwindData;
        Skip = 0;
        InProlog = TRUE;
        Success = FALSE;
        Code = NULL;
        CodeEnd = NULL;
        if (PDATA_FLAG(UnwindData) != PDATA_FLAG_XDATA) {

            //
            // The unwind data is packed: write out the codes it stands for.
            // A function has a prologue and one epilogue, at its end; a
            // function of the second form has no epilogue (it does not
            // return).
            //

            FunctionSize = PDATA_FUNCTION_LENGTH(UnwindData) * 2;
            PrologLength = RtlpExpandPackedUnwindData(UnwindData,
                                                      PrologCodes,
                                                      &EpilogLength,
                                                      EpilogCodes);

            Code = PrologCodes;
            CodeEnd = PrologCodes + PrologLength;
            if (Depth == 0) {
                ScopeSize = RtlpScopeSize(Code, CodeEnd, TRUE);
                if (Offset < ScopeSize) {
                    Skip = ScopeSize - Offset;

                } else if (PDATA_FLAG(UnwindData) == PDATA_FLAG_PACKED) {
                    ScopeSize = RtlpScopeSize(EpilogCodes,
                                              EpilogCodes + EpilogLength,
                                              FALSE);

                    if ((FunctionSize >= ScopeSize) &&
                        (Offset >= (FunctionSize - ScopeSize))) {

                        Code = EpilogCodes;
                        CodeEnd = EpilogCodes + EpilogLength;
                        Skip = Offset - (FunctionSize - ScopeSize);
                        InProlog = FALSE;
                    }
                }
            }

        } else {

            //
            // The unwind data is a record of the image: its header (of two
            // words when the counts do not fit the first), the epilogue
            // scopes, the unwind codes, and the address of the language
            // handler with its data, or of the function table entry of the
            // parent when the codes end with that of a chained scope.
            //

            Xdata = (PULONG)(ImageBase + UnwindData);
            Header = *Xdata++;
            if (XDATA_VERSION(Header) != 0) {
                goto NotUnderstood;
            }

            FunctionSize = XDATA_FUNCTION_LENGTH(Header) * 2;
            EpilogCount = XDATA_EPILOG_COUNT(Header);
            CodeWords = XDATA_CODE_WORDS(Header);
            if ((XDATA_SINGLE_EPILOG(Header) == 0) &&
                (EpilogCount == 0) &&
                (CodeWords == 0)) {

                EpilogCount = XDATA_EXTENDED_EPILOG_COUNT(*Xdata);
                CodeWords = XDATA_EXTENDED_CODE_WORDS(*Xdata);
                Xdata += 1;
            }

            Scopes = Xdata;
            if (XDATA_SINGLE_EPILOG(Header) == 0) {
                Xdata += EpilogCount;
            }

            Code = (PUCHAR)Xdata;
            CodeEnd = Code + (CodeWords * 4);
            if (Depth == 0) {
                if (XDATA_HANDLER(Header) != 0) {
                    Handler = (PEXCEPTION_ROUTINE)(ImageBase + *(PULONG)CodeEnd);
                    *HandlerData = (PVOID)(CodeEnd + sizeof(ULONG));
                }

                //
                // Find where control left the function: in the prologue,
                // whose codes are the first; in an epilogue, whose scope
                // names its first code; or in the body.
                //

                ScopeSize = RtlpScopeSize(Code, CodeEnd, TRUE);
                if (Offset < ScopeSize) {
                    Skip = ScopeSize - Offset;
                    Handler = NULL;

                } else if (XDATA_SINGLE_EPILOG(Header) != 0) {

                    //
                    // One epilogue, at the end of the function: the field of
                    // the count is the index of its first code.
                    //

                    if (EpilogCount < (CodeWords * 4)) {
                        ScopeSize = RtlpScopeSize(Code + EpilogCount, CodeEnd, FALSE);
                        if ((FunctionSize >= ScopeSize) &&
                            (Offset >= (FunctionSize - ScopeSize))) {

                            Skip = Offset - (FunctionSize - ScopeSize);
                            Code += EpilogCount;
                            InProlog = FALSE;
                            Handler = NULL;
                        }
                    }

                } else {
                    for (Index = 0; Index < EpilogCount; Index += 1) {
                        Scope = Scopes[Index];
                        ScopeStart = EPILOG_START_OFFSET(Scope) * 2;
                        if ((Offset < ScopeStart) ||
                            (EPILOG_START_INDEX(Scope) >= (CodeWords * 4))) {

                            continue;
                        }

                        ScopeSize = RtlpScopeSize(Code + EPILOG_START_INDEX(Scope),
                                                  CodeEnd,
                                                  FALSE);

                        if (Offset < (ScopeStart + ScopeSize)) {
                            Skip = Offset - ScopeStart;
                            Code += EPILOG_START_INDEX(Scope);
                            InProlog = FALSE;
                            Handler = NULL;
                            break;
                        }
                    }
                }
            }
        }

        //
        // Undo the instructions of the prologue that were executed and not
        // yet undone by an epilogue.
        //

        Success = RtlpExecuteUnwindCodes(Code,
                                         CodeEnd,
                                         Skip,
                                         InProlog,
                                         ContextRecord,
                                         ContextPointers,
                                         &PcFromRa,
                                         &TrapStack,
                                         &Chained);

        if (Success == FALSE) {
            goto NotUnderstood;
        }

        if (Chained == FALSE) {
            break;
        }

        //
        // The rest of the prologue is that of the parent, all of which was
        // executed.
        //

        if ((PDATA_FLAG(UnwindData) != PDATA_FLAG_XDATA) ||
            (Depth == UNWIND_CHAIN_LIMIT)) {

            goto NotUnderstood;
        }

        FunctionEntry = (PRUNTIME_FUNCTION)(ImageBase + *(PULONG)CodeEnd);
    }

    //
    // The return address is now in ra, unless the frame was that of a trap,
    // and the stack pointer is that of the caller, which is the establisher
    // frame.
    //
    // After a trap the stack pointer is that of the trapped code. In a system
    // service of user mode that is a user address, which the dispatcher of
    // exceptions takes for the end of the kernel stack: the handler of the
    // service dispatcher would never be called. The frame is named by its trap
    // frame then.
    //

    if (PcFromRa != FALSE) {
        ContextRecord->Pc = ContextRecord->Ra;
        ContextRecord->ContextFlags |= CONTEXT_UNWOUND_TO_CALL;
    }

    *EstablisherFrame = (TrapStack != 0) ? TrapStack : ContextRecord->Sp;
    if (HandlerType == UNW_FLAG_NHANDLER) {
        return NULL;
    }

    return Handler;

    //
    // The unwind data is not understood: give the context a program counter
    // that ends the walk (no function is at zero).
    //

NotUnderstood:
    ContextRecord->Pc = 0;
    *EstablisherFrame = ContextRecord->Sp;
    return NULL;
}
