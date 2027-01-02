/*++

Module Name:

    arm64args.cxx

Abstract:

    The arguments of an interpreted call on ARM64, between the place the
    procedure format gives each and the place the ARM64 calling convention
    gives it (the 32-bit port has arm\armargs.cxx for the same end).

    MIDL writes one format for the 64-bit machines: every argument has a
    quadword of an argument block, in the order of the arguments, and the
    engine reads and builds such a block. The procedure's header has a mask
    of the arguments among the first eight that are float or double by
    value (two bits an argument: IA64's floating registers). ARM64 passes
    the arguments that are not floating in x0 - x7 and then on the stack,
    and the floating ones in d0 - d7 and then on the stack, each kind
    counted by itself: the place of an argument depends on those before it.

    NdrpArm64ClientArgs   the registers and the stack of a caller, as a block of the format
    Invoke                a block of the format, as the registers and the stack of the routine called
    NdrpArm64FloatArgMask the mask, of either layout of the procedure's extensions

    There are two layouts. The MIDL of XP knows no ARM64 and writes IA64's:
    ten bytes of extensions, the last two of them the mask. An IDL compiler
    that knows ARM64 (Wine's, whose stubs oleaut32.dll has for IDispatch and
    the other interfaces of Automation, and MIDL since) writes the place of
    each argument instead: after the eight bytes both have, the number of
    quadwords (two bytes), the number of places (one byte) and the places, a
    byte each: 0x80 - 0x87 for x0 - x7, 0x88 - 0x8f for d0 - d7, others for
    the stack.

    Not done (GAPS.md): a structure of more than sixteen bytes passed by
    value, which ARM64 passes by a pointer and the format has in place; a
    structure of floats, which goes in floating registers; a floating
    argument after the eighth argument (the mask does not tell it); float
    or double as the return value of a server routine.

    RISC-V 64 uses this file and arm64\stblsclt.cxx too, under the same
    names: a0 - a7 and fa0 - fa7 for x0 - x7 and d0 - d7. Three things differ.
    A floating argument for which no floating register is left goes in the
    next general register and only then on the stack. And a float in a
    register of 64 bits has to have ones above it, so the mask tells a
    float (1) from a double (2), as that of MIDL does.
    And a routine relies on its caller to have widened an integer of 32 bits
    or less to the whole register, with its sign (one of 32 bits with its
    sign even if it has none): the engine leaves zeros above it, and a
    server would see a negative LONG as a large positive one
    (NdrpRiscvExtendArgs).

--*/

#include "ndrp.h"
#include "interp2.h"

#define ARM64_REGISTER_ARGUMENTS 8
#define ARM64_MASK_ARGUMENTS 8

extern "C"
REGISTER_TYPE
NdrpArm64Call(
    MANAGER_FUNCTION pFunction,
    REGISTER_TYPE *  GeneralRegisters,
    REGISTER_TYPE *  FloatRegisters,
    REGISTER_TYPE *  StackArguments,
    ulong            cStackArguments
    );

ulong
NdrpArm64FloatArgMask(
    void * pHeaderExts
    )
/*++

Routine Description:

    The mask of the floating arguments among the first eight, two bits an
    argument, of the extensions of a procedure's header.

Arguments:

    pHeaderExts - Supplies the extensions, in either layout (see above).

Return Value:

    The mask.

--*/
{
    PNDR_PROC_HEADER_EXTS64 pExts = (PNDR_PROC_HEADER_EXTS64) pHeaderExts;
    uchar *                 pPlaces;
    ulong                   cPlaces;
    ulong                   Mask = 0;
    ulong                   i;

    if ( pExts->Size < sizeof(NDR_PROC_HEADER_EXTS64) )
        return 0;

    if ( pExts->Size == sizeof(NDR_PROC_HEADER_EXTS64) )
        return pExts->FloatArgMask;

    pPlaces = (uchar *) pHeaderExts + sizeof(NDR_PROC_HEADER_EXTS64);
    cPlaces = *pPlaces++;
    if ( cPlaces > (ulong) pExts->Size - sizeof(NDR_PROC_HEADER_EXTS64) - 1 )
        cPlaces = (ulong) pExts->Size - sizeof(NDR_PROC_HEADER_EXTS64) - 1;

    for ( i = 0; i < cPlaces && i < ARM64_MASK_ARGUMENTS; i++ )
        {
        if ( pPlaces[i] >= 0x88 && pPlaces[i] <= 0x8f )
            Mask |= 2 << (2 * i);
        }

#if defined(_RISCV64_)
    //
    // The places do not tell a float from a double. The descriptions of the
    // parameters do, which follow the extensions; their number is the byte
    // before these.
    //

    PPARAM_DESCRIPTION pParams = (PPARAM_DESCRIPTION) ((uchar *) pHeaderExts + pExts->Size);

    for ( i = 0; i < (ulong) ((uchar *) pHeaderExts)[-1]; i++ )
        {
        ulong Slot = pParams[i].StackOffset / sizeof(REGISTER_TYPE);

        if ( Slot < ARM64_MASK_ARGUMENTS &&
             pParams[i].ParamAttr.IsBasetype &&
             !pParams[i].ParamAttr.IsSimpleRef &&
             pParams[i].SimpleType.Type == FC_FLOAT &&
             ((Mask >> (2 * Slot)) & 3) != 0 )
            Mask = (Mask & ~(3 << (2 * Slot))) | (1 << (2 * Slot));
        }
#endif

    return Mask;
}

extern "C"
void
NdrpArm64ClientArgs(
    REGISTER_TYPE *  Block,
    ulong            cArguments,
    ulong            FloatArgMask,
    REGISTER_TYPE *  GeneralRegisters,
    REGISTER_TYPE *  FloatRegisters,
    REGISTER_TYPE *  StackArguments
    )
/*++

Routine Description:

    The arguments of the caller of a stubless proxy method, in the layout of
    the procedure format.

Arguments:

    Block - Receives the arguments, a quadword each.

    cArguments - Supplies their number.

    FloatArgMask - Supplies the mask of the floating arguments of the
        procedure's header.

    GeneralRegisters, FloatRegisters - Supply x0 - x7 and d0 - d7 as the
        caller had them.

    StackArguments - Supplies the arguments the caller has on its stack.

--*/
{
    ulong General = 0;
    ulong Float = 0;
    ulong Stack = 0;
    ulong i;

    for ( i = 0; i < cArguments; i++ )
        {
        if ( i < ARM64_MASK_ARGUMENTS && ((FloatArgMask >> (2 * i)) & 3) != 0 )
            {
            if ( Float < ARM64_REGISTER_ARGUMENTS )
                Block[i] = FloatRegisters[Float++];
#if defined(_RISCV64_)
            else if ( General < ARM64_REGISTER_ARGUMENTS )
                Block[i] = GeneralRegisters[General++];
#endif
            else
                Block[i] = StackArguments[Stack++];
            }
        else
            {
            if ( General < ARM64_REGISTER_ARGUMENTS )
                Block[i] = GeneralRegisters[General++];
            else
                Block[i] = StackArguments[Stack++];
            }
        }
}

extern "C"
REGISTER_TYPE
Invoke(
    MANAGER_FUNCTION pFunction,
    REGISTER_TYPE *  pArgumentList,
    ulong            FloatArgMask,
    ulong            cArguments
    )
/*++

Routine Description:

    This function calls a function with the arguments of an argument block
    of the format, each where the calling convention has it.

Arguments:

    pFunction - Supplies the function to call.

    pArgumentList - Supplies the arguments, a quadword each.

    FloatArgMask - Supplies the mask of the floating arguments.

    cArguments - Supplies the number of arguments.

Return Value:

    The value the function returns.

--*/
{
    REGISTER_TYPE   GeneralRegisters[ARM64_REGISTER_ARGUMENTS];
    REGISTER_TYPE   FloatRegisters[ARM64_REGISTER_ARGUMENTS];
    REGISTER_TYPE * StackArguments;
    ulong           General = 0;
    ulong           Float = 0;
    ulong           Stack = 0;
    ulong           i;

    RtlZeroMemory( GeneralRegisters, sizeof(GeneralRegisters) );
    RtlZeroMemory( FloatRegisters, sizeof(FloatRegisters) );
    StackArguments = (REGISTER_TYPE *) alloca( (cArguments + 1) * sizeof(REGISTER_TYPE) );

    for ( i = 0; i < cArguments; i++ )
        {
        if ( i < ARM64_MASK_ARGUMENTS && ((FloatArgMask >> (2 * i)) & 3) != 0 )
            {
            if ( Float < ARM64_REGISTER_ARGUMENTS )
                {
                FloatRegisters[Float] = pArgumentList[i];
#if defined(_RISCV64_)
                if ( ((FloatArgMask >> (2 * i)) & 3) == 1 )
                    FloatRegisters[Float] |= (REGISTER_TYPE) 0xffffffff00000000;
#endif
                Float++;
                }
#if defined(_RISCV64_)
            else if ( General < ARM64_REGISTER_ARGUMENTS )
                GeneralRegisters[General++] = pArgumentList[i];
#endif
            else
                StackArguments[Stack++] = pArgumentList[i];
            }
        else
            {
            if ( General < ARM64_REGISTER_ARGUMENTS )
                GeneralRegisters[General++] = pArgumentList[i];
            else
                StackArguments[Stack++] = pArgumentList[i];
            }
        }

    return NdrpArm64Call( pFunction, GeneralRegisters, FloatRegisters, StackArguments, Stack );
}

#if defined(_RISCV64_)

void
NdrpRiscvExtendArgs(
    uchar *             pArgBuffer,
    PPARAM_DESCRIPTION  Params,
    long                NumberParams,
    PFORMAT_STRING      pTypeFormat
    )
/*++

Routine Description:

    Widens the integers of an argument block to their quadwords, as a
    routine on RISC-V expects its arguments.

Arguments:

    pArgBuffer - Supplies the argument block.

    Params, NumberParams - Supply the descriptions of the parameters.

    pTypeFormat - Supplies the format string of the types.

--*/
{
    long    n;

    for ( n = 0; n < NumberParams; n++ )
        {
        REGISTER_TYPE * pSlot = (REGISTER_TYPE *) (pArgBuffer + Params[n].StackOffset);
        uchar           Type;

        if ( Params[n].ParamAttr.IsReturn || Params[n].ParamAttr.IsSimpleRef )
            continue;

        if ( Params[n].ParamAttr.IsBasetype )
            Type = Params[n].SimpleType.Type;
        else if ( pTypeFormat[Params[n].TypeOffset] == FC_RANGE )
            Type = pTypeFormat[Params[n].TypeOffset + 1] & 0x0f;
        else
            continue;

        switch ( Type )
            {
            case FC_SMALL:
                *pSlot = (REGISTER_TYPE) (__int64) *(signed char *) pSlot;
                break;
            case FC_BYTE:
            case FC_CHAR:
            case FC_USMALL:
                *pSlot = *(uchar *) pSlot;
                break;
            case FC_SHORT:
                *pSlot = (REGISTER_TYPE) (__int64) *(short *) pSlot;
                break;
            case FC_WCHAR:
            case FC_USHORT:
                *pSlot = *(ushort *) pSlot;
                break;
            case FC_LONG:
            case FC_ULONG:
            case FC_ENUM16:
            case FC_ENUM32:
            case FC_ERROR_STATUS_T:
                *pSlot = (REGISTER_TYPE) (__int64) *(long *) pSlot;
                break;
            }
        }
}

#endif
