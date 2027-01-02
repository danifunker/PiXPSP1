/*++

Module Name:

    vunwind.c

Abstract:

    The virtual unwind of ARM64: RtlVirtualUnwind undoes the effect of the
    prologue of a function on a context record, from the function table
    entry (.pdata) and the unwind data (.xdata) that Microsoft C for ARM64
    and its assembler make, as "ARM64 exception handling" of the compiler's
    documentation describes them. The dispatch of exceptions and the unwind
    of frames (exdsptch.c, AMD64's) are built on it.

    A function table entry either names an unwind data record or holds the
    unwind data itself, packed, for a function of canonical form. A packed
    entry is expanded here to the unwind codes of its prologue and of its
    epilogue, so that one interpreter of unwind codes serves both.

    The unwind codes of a scope (the prologue, or an epilogue) describe one
    instruction each, in the order that undoes them. When control left the
    function inside the prologue, the codes of the instructions not yet
    executed are skipped; inside an epilogue, the codes of the instructions
    already executed.

--*/

#include "ntrtlp.h"

//
// Define the fields of the header of an unwind data record, of an epilogue
// scope, and of a packed function table entry.
//

#define XDATA_FUNCTION_LENGTH(Header) ((Header) & 0x3ffff)
#define XDATA_HANDLER(Header) (((Header) >> 20) & 1)
#define XDATA_SINGLE_EPILOG(Header) (((Header) >> 21) & 1)
#define XDATA_EPILOG_COUNT(Header) (((Header) >> 22) & 0x1f)
#define XDATA_CODE_WORDS(Header) (((Header) >> 27) & 0x1f)

#define XDATA_EXTENDED_EPILOG_COUNT(Word) ((Word) & 0xffff)
#define XDATA_EXTENDED_CODE_WORDS(Word) (((Word) >> 16) & 0xff)

#define EPILOG_START_OFFSET(Scope) ((Scope) & 0x3ffff)
#define EPILOG_START_INDEX(Scope) ((Scope) >> 22)

#define PDATA_FLAG(Data) ((Data) & 3)
#define PDATA_FUNCTION_LENGTH(Data) (((Data) >> 2) & 0x7ff)
#define PDATA_REGF(Data) (((Data) >> 13) & 7)
#define PDATA_REGI(Data) (((Data) >> 16) & 0xf)
#define PDATA_H(Data) (((Data) >> 20) & 1)
#define PDATA_CR(Data) (((Data) >> 21) & 3)
#define PDATA_FRAME_SIZE(Data) (((Data) >> 23) & 0x1ff)

#define PDATA_FLAG_XDATA 0
#define PDATA_FLAG_PACKED 1
#define PDATA_FLAG_PACKED_FRAGMENT 2
#define PDATA_FLAG_LINK 3

//
// Define the unwind codes that the interpreter and the expansion of packed
// unwind data name.
//

#define UWC_ALLOC_S 0x00
#define UWC_SAVE_R19R20_X 0x20
#define UWC_SAVE_FPLR 0x40
#define UWC_SAVE_FPLR_X 0x80
#define UWC_ALLOC_M 0xc0
#define UWC_SAVE_REGP 0xc8
#define UWC_SAVE_REGP_X 0xcc
#define UWC_SAVE_REG 0xd0
#define UWC_SAVE_REG_X 0xd4
#define UWC_SAVE_LRPAIR 0xd6
#define UWC_SAVE_FREGP 0xd8
#define UWC_SAVE_FREGP_X 0xda
#define UWC_SAVE_FREG 0xdc
#define UWC_SAVE_FREG_X 0xde
#define UWC_ALLOC_Z 0xdf
#define UWC_ALLOC_L 0xe0
#define UWC_SET_FP 0xe1
#define UWC_ADD_FP 0xe2
#define UWC_NOP 0xe3
#define UWC_END 0xe4
#define UWC_END_C 0xe5
#define UWC_SAVE_NEXT 0xe6
#define UWC_SAVE_ANY_REG 0xe7
#define UWC_TRAP_FRAME 0xe8
#define UWC_MACHINE_FRAME 0xe9
#define UWC_CONTEXT 0xea
#define UWC_EC_CONTEXT 0xeb
#define UWC_CLEAR_UNWOUND_TO_CALL 0xec
#define UWC_PAC_SIGN_LR 0xfc

//
// Define the length in bytes of an unwind code, by the upper bits of its
// first byte: one byte below 0xc0, two bytes from 0xc0 to 0xdf, and by this
// table from 0xe0.
//

static const UCHAR RtlpUnwindCodeLength[32] = {
    4, 1, 2, 1, 1, 1, 1, 3,             // 0xe0 - 0xe7
    1, 1, 1, 1, 1, 1, 1, 1,             // 0xe8 - 0xef
    1, 1, 1, 1, 1, 1, 1, 1,             // 0xf0 - 0xf7
    2, 3, 4, 5, 1, 1, 1, 1              // 0xf8 - 0xff
};

#define UNWIND_CODE_LENGTH(Code) \
    ((Code) < 0xc0 ? 1 : ((Code) < 0xe0 ? 2 : RtlpUnwindCodeLength[(Code) - 0xe0]))

#define UNWIND_CODE_IS_END(Code) (((Code) == UWC_END) || ((Code) == UWC_END_C))

//
// The codes of the frames that assembler routines of the system build (a
// trap frame, a machine frame, a context record) describe no instruction.
//

#define UNWIND_CODE_IS_CUSTOM(Code) (((Code) & 0xf8) == 0xe8)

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

    N.B. An entry that links to another (the entry of a jump island) holds
         no length: it is taken for one instruction.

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

    return FunctionEntry->BeginAddress + (Length * 4);
}

static
ULONG
RtlpScopeLength (
    IN PUCHAR Code,
    IN PUCHAR CodeEnd
    )

/*++

Routine Description:

    This function counts the instructions that the unwind codes of a scope
    describe, up to the code that ends the scope.

Arguments:

    Code - Supplies the address of the first unwind code of the scope.

    CodeEnd - Supplies the address of the end of the unwind codes.

Return Value:

    The number of instructions of the scope.

--*/

{

    ULONG Count;

    Count = 0;
    while ((Code < CodeEnd) && !UNWIND_CODE_IS_END(*Code)) {
        if (!UNWIND_CODE_IS_CUSTOM(*Code)) {
            Count += 1;
        }

        Code += UNWIND_CODE_LENGTH(*Code);
    }

    return Count;
}

static
VOID
RtlpRestoreIntegers (
    IN OUT PCONTEXT ContextRecord,
    IN OUT PKNONVOLATILE_CONTEXT_POINTERS ContextPointers OPTIONAL,
    IN ULONG Register,
    IN ULONG Count,
    IN ULONG64 Address
    )

/*++

Routine Description:

    This function restores consecutive integer registers of a context record
    from consecutive stack slots, and records where the nonvolatile ones
    were saved.

Arguments:

    ContextRecord - Supplies the address of the context record.

    ContextPointers - Supplies an optional pointer to a context pointers
        record.

    Register - Supplies the number of the first register (30 is lr).

    Count - Supplies the number of registers.

    Address - Supplies the address of the first slot.

Return Value:

    None.

--*/

{

    PULONG64 Slot;

    Slot = (PULONG64)Address;
    for (; Count != 0; Count -= 1, Register += 1, Slot += 1) {
        if (Register > 30) {
            break;
        }

        ContextRecord->X[Register] = *Slot;
        if (ARGUMENT_PRESENT(ContextPointers) && (Register >= 19)) {
            (&ContextPointers->X19)[Register - 19] = Slot;
        }
    }

    return;
}

static
VOID
RtlpRestoreFloats (
    IN OUT PCONTEXT ContextRecord,
    IN OUT PKNONVOLATILE_CONTEXT_POINTERS ContextPointers OPTIONAL,
    IN ULONG Register,
    IN ULONG Count,
    IN ULONG64 Address
    )

/*++

Routine Description:

    This function restores the low halves of consecutive floating registers
    of a context record from consecutive stack slots, and records where the
    nonvolatile ones (d8 to d15) were saved.

Arguments:

    ContextRecord - Supplies the address of the context record.

    ContextPointers - Supplies an optional pointer to a context pointers
        record.

    Register - Supplies the number of the first register.

    Count - Supplies the number of registers.

    Address - Supplies the address of the first slot.

Return Value:

    None.

--*/

{

    PULONG64 Slot;

    Slot = (PULONG64)Address;
    for (; Count != 0; Count -= 1, Register += 1, Slot += 1) {
        if (Register > 31) {
            break;
        }

        ContextRecord->V[Register].Low = *Slot;
        if (ARGUMENT_PRESENT(ContextPointers) &&
            (Register >= 8) && (Register <= 15)) {

            (&ContextPointers->D8)[Register - 8] = Slot;
        }
    }

    return;
}

static
BOOLEAN
RtlpExecuteUnwindCodes (
    IN PUCHAR Code,
    IN PUCHAR CodeEnd,
    IN ULONG Skip,
    IN OUT PCONTEXT ContextRecord,
    IN OUT PKNONVOLATILE_CONTEXT_POINTERS ContextPointers OPTIONAL,
    OUT PBOOLEAN PcFromLr,
    OUT PULONG64 TrapStack
    )

/*++

Routine Description:

    This function executes unwind codes on a context record, up to the code
    that ends the function: each code undoes the instruction of a prologue
    that it describes.

Arguments:

    Code - Supplies the address of the first unwind code.

    CodeEnd - Supplies the address of the end of the unwind codes.

    Skip - Supplies the number of instructions whose codes are skipped
        before any is executed.

    ContextRecord - Supplies the address of the context record.

    ContextPointers - Supplies an optional pointer to a context pointers
        record.

    PcFromLr - Supplies a pointer to a variable that is cleared when the
        codes gave the context its program counter (the frame of a trap or
        a context record), and the return address is not in lr.

    TrapStack - Supplies a pointer to a variable that receives the address of
        the frame of a trap or of a machine frame, if the codes name one, and
        is not written otherwise.

Return Value:

    FALSE is returned for an unwind code that is not known, and TRUE
    otherwise.

--*/

{

    UCHAR Byte;
    ULONG Flags;
    ULONG Length;
    ULONG Next;
    ULONG Offset;
    ULONG Register;
    PCONTEXT SavedContext;
    PKTRAP_FRAME TrapFrame;
    ULONG64 Value;

    //
    // Skip the codes of the instructions that are not to be undone. The end
    // of a chained scope is not an instruction and is not skipped over: the
    // codes that follow it are those of the parent's prologue.
    //

    while ((Skip != 0) && (Code < CodeEnd) && !UNWIND_CODE_IS_END(*Code)) {
        if (!UNWIND_CODE_IS_CUSTOM(*Code)) {
            Skip -= 1;
        }

        Code += UNWIND_CODE_LENGTH(*Code);
    }

    //
    // Execute codes. A "save next" code comes before the save of a pair that
    // it continues (the codes are in the order that undoes the prologue):
    // such codes are counted, and the pairs they stand for are restored with
    // the pair.
    //

    Next = 0;
    while (Code < CodeEnd) {
        Byte = Code[0];
        Length = UNWIND_CODE_LENGTH(Byte);
        if ((Code + Length) > CodeEnd) {
            return FALSE;
        }

        if (Byte < 0x20) {

            //
            // alloc_s: sub sp, sp, #(x * 16)
            //

            ContextRecord->Sp += 16 * (Byte & 0x1f);

        } else if (Byte < 0x40) {

            //
            // save_r19r20_x: stp x19, x20, [sp, #-(z * 8)]!
            //

            RtlpRestoreIntegers(ContextRecord,
                                ContextPointers,
                                19,
                                2 + (2 * Next),
                                ContextRecord->Sp);

            ContextRecord->Sp += 8 * (Byte & 0x1f);
            Next = 0;

        } else if (Byte < 0x80) {

            //
            // save_fplr: stp x29, lr, [sp, #(z * 8)]
            //

            RtlpRestoreIntegers(ContextRecord,
                                ContextPointers,
                                29,
                                2,
                                ContextRecord->Sp + (8 * (Byte & 0x3f)));

        } else if (Byte < 0xc0) {

            //
            // save_fplr_x: stp x29, lr, [sp, #-((z + 1) * 8)]!
            //

            RtlpRestoreIntegers(ContextRecord,
                                ContextPointers,
                                29,
                                2,
                                ContextRecord->Sp);

            ContextRecord->Sp += 8 * ((Byte & 0x3f) + 1);

        } else if (Byte < 0xc8) {

            //
            // alloc_m: sub sp, sp, #(x * 16)
            //

            ContextRecord->Sp += 16 * (((Byte & 7) << 8) | Code[1]);

        } else if (Byte < 0xcc) {

            //
            // save_regp: stp x(19 + x), x(20 + x), [sp, #(z * 8)]
            //

            Register = 19 + (((Byte & 3) << 2) | (Code[1] >> 6));
            RtlpRestoreIntegers(ContextRecord,
                                ContextPointers,
                                Register,
                                2 + (2 * Next),
                                ContextRecord->Sp + (8 * (Code[1] & 0x3f)));

            Next = 0;

        } else if (Byte < 0xd0) {

            //
            // save_regp_x: stp x(19 + x), x(20 + x), [sp, #-((z + 1) * 8)]!
            //

            Register = 19 + (((Byte & 3) << 2) | (Code[1] >> 6));
            RtlpRestoreIntegers(ContextRecord,
                                ContextPointers,
                                Register,
                                2 + (2 * Next),
                                ContextRecord->Sp);

            ContextRecord->Sp += 8 * ((Code[1] & 0x3f) + 1);
            Next = 0;

        } else if (Byte < 0xd4) {

            //
            // save_reg: str x(19 + x), [sp, #(z * 8)]
            //

            Register = 19 + (((Byte & 3) << 2) | (Code[1] >> 6));
            RtlpRestoreIntegers(ContextRecord,
                                ContextPointers,
                                Register,
                                1,
                                ContextRecord->Sp + (8 * (Code[1] & 0x3f)));

        } else if (Byte < 0xd6) {

            //
            // save_reg_x: str x(19 + x), [sp, #-((z + 1) * 8)]!
            //

            Register = 19 + (((Byte & 1) << 3) | (Code[1] >> 5));
            RtlpRestoreIntegers(ContextRecord,
                                ContextPointers,
                                Register,
                                1,
                                ContextRecord->Sp);

            ContextRecord->Sp += 8 * ((Code[1] & 0x1f) + 1);

        } else if (Byte < 0xd8) {

            //
            // save_lrpair: stp x(19 + 2 * x), lr, [sp, #(z * 8)]
            //

            Register = 19 + (2 * (((Byte & 1) << 2) | (Code[1] >> 6)));
            Offset = 8 * (Code[1] & 0x3f);
            RtlpRestoreIntegers(ContextRecord,
                                ContextPointers,
                                Register,
                                1,
                                ContextRecord->Sp + Offset);

            RtlpRestoreIntegers(ContextRecord,
                                ContextPointers,
                                30,
                                1,
                                ContextRecord->Sp + Offset + 8);

        } else if (Byte < 0xda) {

            //
            // save_fregp: stp d(8 + x), d(9 + x), [sp, #(z * 8)]
            //

            Register = 8 + (((Byte & 1) << 2) | (Code[1] >> 6));
            RtlpRestoreFloats(ContextRecord,
                              ContextPointers,
                              Register,
                              2 + (2 * Next),
                              ContextRecord->Sp + (8 * (Code[1] & 0x3f)));

            Next = 0;

        } else if (Byte < 0xdc) {

            //
            // save_fregp_x: stp d(8 + x), d(9 + x), [sp, #-((z + 1) * 8)]!
            //

            Register = 8 + (((Byte & 1) << 2) | (Code[1] >> 6));
            RtlpRestoreFloats(ContextRecord,
                              ContextPointers,
                              Register,
                              2 + (2 * Next),
                              ContextRecord->Sp);

            ContextRecord->Sp += 8 * ((Code[1] & 0x3f) + 1);
            Next = 0;

        } else if (Byte < 0xde) {

            //
            // save_freg: str d(8 + x), [sp, #(z * 8)]
            //

            Register = 8 + (((Byte & 1) << 2) | (Code[1] >> 6));
            RtlpRestoreFloats(ContextRecord,
                              ContextPointers,
                              Register,
                              1,
                              ContextRecord->Sp + (8 * (Code[1] & 0x3f)));

        } else if (Byte == UWC_SAVE_FREG_X) {

            //
            // save_freg_x: str d(8 + x), [sp, #-((z + 1) * 8)]!
            //

            Register = 8 + (Code[1] >> 5);
            RtlpRestoreFloats(ContextRecord,
                              ContextPointers,
                              Register,
                              1,
                              ContextRecord->Sp);

            ContextRecord->Sp += 8 * ((Code[1] & 0x1f) + 1);

        } else if (Byte == UWC_ALLOC_L) {

            //
            // alloc_l: sub sp, sp, #(x * 16)
            //

            ContextRecord->Sp +=
                16 * (((ULONG)Code[1] << 16) | ((ULONG)Code[2] << 8) | Code[3]);

        } else if (Byte == UWC_SET_FP) {

            //
            // set_fp: mov x29, sp
            //

            ContextRecord->Sp = ContextRecord->Fp;

        } else if (Byte == UWC_ADD_FP) {

            //
            // add_fp: add x29, sp, #(x * 8)
            //

            ContextRecord->Sp = ContextRecord->Fp - (8 * Code[1]);

        } else if ((Byte == UWC_NOP) || (Byte == UWC_PAC_SIGN_LR)) {

            //
            // nop: an instruction of the prologue that needs no undoing.
            // pac_sign_lr: the system signs no return addresses.
            //

            NOTHING;

        } else if (Byte == UWC_END) {

            //
            // end: the end of the unwind codes of the function.
            //

            return TRUE;

        } else if (Byte == UWC_END_C) {

            //
            // end_c: the end of the codes of a chained scope. The codes of
            // the prologue it is chained to follow.
            //

            NOTHING;

        } else if (Byte == UWC_SAVE_NEXT) {

            //
            // save_next: the pair after the pair the following code saves.
            //

            Next += 1;

        } else if (Byte == UWC_SAVE_ANY_REG) {

            //
            // save_any_reg: 0pxrrrrr ttoooooo - one register r (p = 0) or
            // the pair r, r + 1 (p = 1), an integer (t = 0), d (t = 1) or q
            // (t = 2) register, at [sp, #offset] (x = 0) or at
            // [sp, #-offset]! (x = 1). The offset is in units of 16 bytes
            // for a pair, a q register or an indexed store, and of 8 bytes
            // otherwise.
            //

            if (((Code[1] & 0x80) != 0) || ((Code[2] >> 6) == 3)) {
                return FALSE;
            }

            Register = Code[1] & 0x1f;
            Offset = Code[2] & 0x3f;
            if (((Code[1] & 0x60) != 0) || ((Code[2] >> 6) == 2)) {
                Offset *= 16;

            } else {
                Offset *= 8;
            }

            Value = ContextRecord->Sp;
            if ((Code[1] & 0x20) == 0) {
                Value += Offset;
            }

            Length = (Code[1] & 0x40) != 0 ? 2 + (2 * Next) : 1;
            if ((Code[2] >> 6) == 0) {
                RtlpRestoreIntegers(ContextRecord,
                                    ContextPointers,
                                    Register,
                                    Length,
                                    Value);

            } else if ((Code[2] >> 6) == 1) {
                RtlpRestoreFloats(ContextRecord,
                                  ContextPointers,
                                  Register,
                                  Length,
                                  Value);

            } else {
                for (; (Length != 0) && (Register < 32); Length -= 1) {
                    ContextRecord->V[Register] = *(PNEON128)Value;
                    if (ARGUMENT_PRESENT(ContextPointers) &&
                        (Register >= 8) && (Register <= 15)) {

                        (&ContextPointers->D8)[Register - 8] = (PULONG64)Value;
                    }

                    Register += 1;
                    Value += sizeof(NEON128);
                }
            }

            if ((Code[1] & 0x20) != 0) {
                ContextRecord->Sp += Offset;
            }

            Length = 3;
            Next = 0;

        } else if (Byte == UWC_TRAP_FRAME) {

            //
            // The stack pointer is the address of a trap frame: the state
            // of the interrupted code is the trap frame's. The nonvolatile
            // registers are those of the context as it is.
            //

            TrapFrame = (PKTRAP_FRAME)ContextRecord->Sp;
            *TrapStack = ContextRecord->Sp;
            RtlCopyMemory(&ContextRecord->X0, &TrapFrame->X0, 19 * sizeof(ULONG64));
            ContextRecord->Fp = TrapFrame->Fp;
            ContextRecord->Lr = TrapFrame->Lr;
            ContextRecord->Pc = TrapFrame->Pc;
            ContextRecord->Cpsr = TrapFrame->Cpsr;
            ContextRecord->Fpcr = TrapFrame->Fpcr;
            ContextRecord->Fpsr = TrapFrame->Fpsr;
            RtlCopyMemory(&ContextRecord->V[0], &TrapFrame->V[0], sizeof(TrapFrame->V));
            ContextRecord->Sp = TrapFrame->Sp;
            ContextRecord->ContextFlags &= ~CONTEXT_UNWOUND_TO_CALL;
            *PcFromLr = FALSE;

        } else if (Byte == UWC_MACHINE_FRAME) {

            //
            // The stack pointer is the address of a machine frame: the stack
            // pointer and the program counter of the interrupted code.
            //

            Value = ContextRecord->Sp;
            *TrapStack = Value;
            ContextRecord->Pc = ((PULONG64)Value)[1];
            ContextRecord->Sp = ((PULONG64)Value)[0];
            ContextRecord->ContextFlags &= ~CONTEXT_UNWOUND_TO_CALL;
            *PcFromLr = FALSE;

        } else if (Byte == UWC_CONTEXT) {

            //
            // The stack pointer is the address of a context record.
            //

            SavedContext = (PCONTEXT)ContextRecord->Sp;
            Flags = ContextRecord->ContextFlags & ~CONTEXT_UNWOUND_TO_CALL;
            Flags |= SavedContext->ContextFlags & CONTEXT_UNWOUND_TO_CALL;
            if (ARGUMENT_PRESENT(ContextPointers)) {
                for (Register = 19; Register <= 30; Register += 1) {
                    (&ContextPointers->X19)[Register - 19] =
                        &SavedContext->X[Register];
                }

                for (Register = 8; Register <= 15; Register += 1) {
                    (&ContextPointers->D8)[Register - 8] =
                        (PULONG64)&SavedContext->V[Register];
                }
            }

            RtlCopyMemory(ContextRecord, SavedContext, sizeof(CONTEXT));
            ContextRecord->ContextFlags = Flags;
            *PcFromLr = FALSE;

        } else if (Byte == UWC_CLEAR_UNWOUND_TO_CALL) {
            ContextRecord->ContextFlags &= ~CONTEXT_UNWOUND_TO_CALL;

        } else {

            //
            // An unwind code of the scalable vector extension, of the
            // emulation compatible context, or a reserved one.
            //

            return FALSE;
        }

        Code += Length;
    }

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
    table entry. Such a function has the canonical prologue of the
    compiler's documentation, in this order:

        the save of x19 to x(18 + RegI) in pairs, the first with the
            allocation of the register save area;
        the save of lr when the function is not chained and saves it
            (CR = 1): with the last integer register when their number is
            odd, alone otherwise;
        the save of d8 to d(8 + RegF) in pairs (and one alone);
        four instructions that home the argument registers (H = 1);
        the allocation of the local area, with the frame record and the
            frame pointer when the function is chained (CR = 2, 3): the
            frame record is stored with the allocation when the area is not
            above 512 bytes, and at its bottom after it otherwise.

    The codes are written in the order that undoes the prologue. The
    epilogue's are the same without the frame pointer and the homing
    instructions, which it has no instructions for.

Arguments:

    UnwindData - Supplies the packed unwind data.

    Prolog - Supplies a buffer that receives the codes of the prologue (40
        bytes are enough).

    EpilogLength - Supplies a pointer to a variable that receives the length
        in bytes of the codes of the epilogue.

    Epilog - Supplies a buffer that receives the codes of the epilogue.

Return Value:

    The length in bytes of the codes of the prologue.

--*/

{

    ULONG Cr;
    ULONG E;
    ULONG FloatCount;
    ULONG FloatSize;
    ULONG Homes;
    LONG Index;
    ULONG IntegerCount;
    ULONG IntegerSize;
    ULONG LocalSize;
    ULONG P;
    ULONG RegF;
    ULONG RegI;
    ULONG SaveCount;
    ULONG SaveSize;

    //
    // Each code is written to both: the prologue's alone are written apart.
    //

#define BOTH1(x) { Prolog[P++] = (UCHAR)(x); Epilog[E++] = (UCHAR)(x); }
#define BOTH2(x, y) { BOTH1(x); BOTH1(y); }

    P = 0;
    E = 0;
    RegF = PDATA_REGF(UnwindData);
    RegI = PDATA_REGI(UnwindData);
    Cr = PDATA_CR(UnwindData);
    Homes = PDATA_H(UnwindData);
    IntegerSize = RegI * 8;
    if (Cr == 1) {
        IntegerSize += 8;
    }

    FloatSize = RegF * 8;
    if (RegF != 0) {
        FloatSize += 8;
    }

    SaveSize = (IntegerSize + FloatSize + (8 * 8 * Homes) + 0xf) & ~0xf;
    LocalSize = (PDATA_FRAME_SIZE(UnwindData) * 16) - SaveSize;
    IntegerCount = IntegerSize / 8;
    FloatCount = FloatSize / 8;
    SaveCount = SaveSize / 8;

    //
    // A function that homes its arguments and saves no register has no
    // register save area of its own: the home area is part of the locals.
    //

    if ((Homes != 0) && (RegI == 0) && (RegF == 0) && (Cr != 1)) {
        LocalSize += SaveSize;
        Homes = 0;
    }

    //
    // The local area, the frame record and the frame pointer.
    //

    if (Cr >= 2) {
        Prolog[P++] = UWC_SET_FP;
        if (LocalSize <= 512) {
            BOTH1(UWC_SAVE_FPLR_X | ((LocalSize / 8) - 1));

        } else {
            BOTH1(UWC_SAVE_FPLR);
        }
    }

    if (((Cr < 2) && (LocalSize != 0)) || (LocalSize > 512)) {
        if (LocalSize <= 4080) {
            if (LocalSize < 512) {
                BOTH1(UWC_ALLOC_S | (LocalSize / 16));

            } else {
                BOTH2(UWC_ALLOC_M | ((LocalSize / 16) >> 8), (LocalSize / 16) & 0xff);
            }

        } else {
            if ((LocalSize - 4080) < 512) {
                BOTH1(UWC_ALLOC_S | ((LocalSize - 4080) / 16));

            } else {
                BOTH2(UWC_ALLOC_M | (((LocalSize - 4080) / 16) >> 8),
                      ((LocalSize - 4080) / 16) & 0xff);
            }

            BOTH2(UWC_ALLOC_M | ((4080 / 16) >> 8), (4080 / 16) & 0xff);
        }
    }

    //
    // The homing of the argument registers.
    //

    if (Homes != 0) {
        Prolog[P++] = UWC_NOP;
        Prolog[P++] = UWC_NOP;
        Prolog[P++] = UWC_NOP;
        Prolog[P++] = UWC_NOP;
    }

    //
    // The floating registers d8 to d(8 + RegF): the last alone when their
    // number is odd; the first pair allocates the register save area when
    // no integer register is saved.
    //

    if (RegF != 0) {
        if ((RegF % 2) == 0) {
            BOTH2(UWC_SAVE_FREG | (RegF >> 2),
                  ((RegF & 3) << 6) | (IntegerCount + FloatCount - 1));
        }

        for (Index = ((RegF + 1) / 2) - 1; Index >= 0; Index -= 1) {
            if ((Index == 0) && (IntegerSize == 0)) {
                BOTH2(UWC_SAVE_FREGP_X, SaveCount - 1);

            } else {
                BOTH2(UWC_SAVE_FREGP | ((2 * Index) >> 2),
                      (((2 * Index) & 3) << 6) | (IntegerCount + (2 * Index)));
            }
        }
    }

    //
    // The link register of a function that is not chained, saved alone
    // when the number of integer registers is even (and with the allocation
    // of the register save area when there is none).
    //

    if ((Cr == 1) && ((RegI % 2) == 0)) {
        if (RegI == 0) {
            BOTH2(UWC_SAVE_REG_X | ((30 - 19) >> 3),
                  (((30 - 19) & 7) << 5) | (SaveCount - 1));

        } else {
            BOTH2(UWC_SAVE_REG | ((30 - 19) >> 2),
                  (((30 - 19) & 3) << 6) | (IntegerCount - 1));
        }
    }

    //
    // The integer registers x19 to x(18 + RegI): the last alone when their
    // number is odd, or with the link register; the first pair allocates
    // the register save area.
    //

    if (RegI != 0) {
        if ((RegI % 2) != 0) {
            if (Cr == 1) {
                BOTH2(UWC_SAVE_LRPAIR | (((RegI - 1) / 2) >> 2),
                      ((((RegI - 1) / 2) & 3) << 6) | (IntegerCount - 2));

                if (RegI == 1) {
                    BOTH1(UWC_ALLOC_S | (SaveSize / 16));
                }

            } else if (RegI == 1) {
                BOTH2(UWC_SAVE_REG_X, SaveCount - 1);

            } else {
                BOTH2(UWC_SAVE_REG | ((RegI - 1) >> 2),
                      (((RegI - 1) & 3) << 6) | (RegI - 1));
            }
        }

        for (Index = (RegI / 2) - 1; Index >= 0; Index -= 1) {
            if (Index != 0) {
                BOTH2(UWC_SAVE_REGP | ((2 * Index) >> 2),
                      (((2 * Index) & 3) << 6) | (2 * Index));

            } else {
                BOTH2(UWC_SAVE_REGP_X, SaveCount - 1);
            }
        }
    }

    if (Cr == 2) {
        BOTH1(UWC_PAC_SIGN_LR);
    }

    BOTH1(UWC_END);

#undef BOTH1
#undef BOTH2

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
        function at its entry, which is the stack pointer of its caller. Of
        a function that a trap entered it is the address of the trap frame:
        the stack pointer of the trapped code may be that of user mode.

    ContextPointers - Supplies an optional pointer to a context pointers
        record.

Return Value:

    If control did not leave the specified function in either the prologue
    or an epilogue and a handler of the proper type is associated with the
    function, then the address of the language specific exception handler
    is returned. Otherwise, NULL is returned.

--*/

{

    PUCHAR Code;
    PUCHAR CodeEnd;
    ULONG CodeWords;
    UCHAR EpilogCodes[40];
    ULONG EpilogCount;
    ULONG EpilogLength;
    ULONG FunctionLength;
    PEXCEPTION_ROUTINE Handler;
    ULONG Header;
    ULONG Index;
    ULONG Offset;
    BOOLEAN PcFromLr;
    UCHAR PrologCodes[40];
    ULONG PrologLength;
    ULONG Scope;
    ULONG ScopeLength;
    PULONG Scopes;
    ULONG ScopeStart;
    ULONG Skip;
    BOOLEAN Success;
    ULONG64 TrapStack;
    ULONG UnwindData;
    PULONG Xdata;

    Handler = NULL;
    *HandlerData = NULL;
    PcFromLr = TRUE;
    TrapStack = 0;

    //
    // An entry that links to another stands for a piece of code apart from
    // its function (a jump island), which unwinds as the function does.
    //

    UnwindData = FunctionEntry->UnwindData;
    Index = 0;
    while ((PDATA_FLAG(UnwindData) == PDATA_FLAG_LINK) && (Index < 16)) {
        FunctionEntry = (PRUNTIME_FUNCTION)(ImageBase + (UnwindData & ~3));
        UnwindData = FunctionEntry->UnwindData;
        ControlPc = ImageBase + RtlpFunctionEnd(FunctionEntry, ImageBase) - 4;
        Index += 1;
    }

    //
    // Compute the number of the instruction at which control left the
    // function.
    //

    Offset = (ULONG)((ControlPc - (ImageBase + FunctionEntry->BeginAddress)) / 4);
    Skip = 0;
    if (PDATA_FLAG(UnwindData) != PDATA_FLAG_XDATA) {

        //
        // The unwind data is packed: write out the codes it stands for.
        // Only a function of the first form has a prologue and an epilogue
        // (one, at its end, which the return instruction ends); the other
        // is a part of a function, between them.
        //

        FunctionLength = PDATA_FUNCTION_LENGTH(UnwindData);
        PrologLength = RtlpExpandPackedUnwindData(UnwindData,
                                                  PrologCodes,
                                                  &EpilogLength,
                                                  EpilogCodes);

        Code = PrologCodes;
        CodeEnd = PrologCodes + PrologLength;
        if (PDATA_FLAG(UnwindData) == PDATA_FLAG_PACKED) {
            ScopeLength = RtlpScopeLength(PrologCodes, CodeEnd);
            if (Offset < ScopeLength) {
                Skip = ScopeLength - Offset;

            } else {
                ScopeLength = RtlpScopeLength(EpilogCodes,
                                              EpilogCodes + EpilogLength) + 1;

                if ((FunctionLength >= ScopeLength) &&
                    (Offset >= (FunctionLength - ScopeLength))) {

                    Code = EpilogCodes;
                    CodeEnd = EpilogCodes + EpilogLength;
                    Skip = Offset - (FunctionLength - ScopeLength);
                }
            }
        }

    } else {

        //
        // The unwind data is a record of the image: its header (of two
        // words when the counts do not fit the first), the epilogue scopes,
        // the unwind codes, and the address of the language handler with
        // its data.
        //

        Xdata = (PULONG)(ImageBase + UnwindData);
        Header = *Xdata++;
        FunctionLength = XDATA_FUNCTION_LENGTH(Header);
        EpilogCount = XDATA_EPILOG_COUNT(Header);
        CodeWords = XDATA_CODE_WORDS(Header);
        if ((EpilogCount == 0) && (CodeWords == 0)) {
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
        if (XDATA_HANDLER(Header) != 0) {
            Handler = (PEXCEPTION_ROUTINE)(ImageBase + *(PULONG)CodeEnd);
            *HandlerData = (PVOID)(CodeEnd + sizeof(ULONG));
        }

        //
        // Find where control left the function: in the prologue, whose
        // codes are the first; in an epilogue, whose scope names its first
        // code; or in the body.
        //

        ScopeLength = RtlpScopeLength(Code, CodeEnd);
        if (Offset < ScopeLength) {
            Skip = ScopeLength - Offset;
            Handler = NULL;

        } else if (XDATA_SINGLE_EPILOG(Header) != 0) {

            //
            // One epilogue, at the end of the function: the field of the
            // count is the index of its first code.
            //

            if (EpilogCount < (CodeWords * 4)) {
                ScopeLength = RtlpScopeLength(Code + EpilogCount, CodeEnd) + 1;
                if ((FunctionLength >= ScopeLength) &&
                    (Offset >= (FunctionLength - ScopeLength))) {

                    Skip = Offset - (FunctionLength - ScopeLength);
                    Code += EpilogCount;
                    Handler = NULL;
                }
            }

        } else {
            for (Index = 0; Index < EpilogCount; Index += 1) {
                Scope = Scopes[Index];
                ScopeStart = EPILOG_START_OFFSET(Scope);
                if (Offset < ScopeStart) {
                    break;
                }

                if (EPILOG_START_INDEX(Scope) >= (CodeWords * 4)) {
                    continue;
                }

                ScopeLength =
                    RtlpScopeLength(Code + EPILOG_START_INDEX(Scope), CodeEnd) + 1;

                if (Offset < (ScopeStart + ScopeLength)) {
                    Skip = Offset - ScopeStart;
                    Code += EPILOG_START_INDEX(Scope);
                    Handler = NULL;
                    break;
                }
            }
        }
    }

    //
    // Undo the instructions of the prologue that were executed and not yet
    // undone by an epilogue. The return address is then in lr, unless the
    // frame was that of a trap, and the stack pointer is that of the caller,
    // which is the establisher frame.
    //

    Success = RtlpExecuteUnwindCodes(Code,
                                     CodeEnd,
                                     Skip,
                                     ContextRecord,
                                     ContextPointers,
                                     &PcFromLr,
                                     &TrapStack);

    if (Success == FALSE) {

        //
        // The unwind data is not understood: give the context a program
        // counter that ends the walk (no function is at zero).
        //

        ContextRecord->Pc = 0;
        *EstablisherFrame = ContextRecord->Sp;
        return NULL;
    }

    if (PcFromLr != FALSE) {
        ContextRecord->Pc = ContextRecord->Lr;
        ContextRecord->ContextFlags |= CONTEXT_UNWOUND_TO_CALL;
    }

    //
    // After a trap the stack pointer is that of the trapped code. In a system
    // service of user mode that is an address the program chose, which the
    // dispatcher of exceptions takes for the end of the kernel stack: the
    // handler of the service dispatcher was never called, and a program that
    // made a system service call with a stack pointer that cannot be read
    // stopped the system (KMODE_EXCEPTION_NOT_HANDLED). Such a frame is named
    // by the address of its trap frame.
    //

    *EstablisherFrame = (TrapStack != 0) ? TrapStack : ContextRecord->Sp;
    if (HandlerType == UNW_FLAG_NHANDLER) {
        return NULL;
    }

    return Handler;
}
