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

    Not done (GAPS.md): a structure of more than sixteen bytes passed by
    value, which ARM64 passes by a pointer and the format has in place; a
    structure of floats, which goes in floating registers; a floating
    argument after the eighth argument (the mask does not tell it); float
    or double as the return value of a server routine.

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
                FloatRegisters[Float++] = pArgumentList[i];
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
