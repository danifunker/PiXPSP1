/*++

Module Name:

    armargs.cxx

Abstract:

    PiXP: the arguments of an interpreted call on ARM, between the place the procedure format gives each
    and the place the ARM calling convention gives it.

    MIDL writes the stack offset of each parameter for a 32-bit machine that packs its arguments in words
    (x86): the NDR engine reads and builds an argument block at those offsets. ARM passes the same words in
    r0 - r3 and on the stack, which arm\stubless.asm makes one array of, but a 64-bit argument, or a
    structure passed by value that holds one, starts at an offset of that array that is a multiple of
    eight: it, and every argument after it, may be four bytes further than the format says. Until
    2026-11-26 such a method was not served: _IWmiProviderFactory::GetProvider of WMI takes a structure
    with a 64-bit handle by value as its first argument, the pointer of its last, [out] argument was read
    from the wrong word, and every query of WMI ended with 0xC0000005 (NdrClientZeroOut).

    NdrpArmClientArgs   the argument array of a caller, as a block in the layout of the format
    NdrpArmServerArgs   the block of the format, as the argument array of the routine to call

    Both walk the parameter descriptions of an -Oicf procedure (NdrClientCall2, NdrStubCall2). An argument is
    aligned to eight where it is a hyper passed by value, a structure by value whose alignment the type
    format gives as eight, or a user-marshalled type by value whose size in memory is a multiple of eight
    (VARIANT; the format does not give its alignment in memory).

    Not done: float and double arguments by value, which ARM passes in the floating point registers: a
    procedure with one is left as it was (its arguments at the offsets of the format). GAPS.md.

--*/

#include <stdarg.h>
#include "ndrp.h"
#include "hndl.h"
#include "interp2.h"
#include "ndrtypes.h"

#define ARM_OI_HAS_RPCFLAGS         0x08

#define ARM_PARAM_IS_RETURN         0x0020
#define ARM_PARAM_IS_BASETYPE       0x0040
#define ARM_PARAM_IS_BY_VALUE       0x0080
#define ARM_PARAM_IS_SIMPLE_REF     0x0100

#define ARM_OI2_HAS_RETURN          0x04
#define ARM_OI2_HAS_EXTENSIONS      0x40

#define ARM_MAX_PARAMS              64

typedef struct _ARM_ARG
{
    ushort  FormatOffset;   // where the format has the argument
    ushort  ArmOffset;      // where the calling convention has it
    ushort  Size;           // its bytes, a multiple of four
} ARM_ARG;

typedef struct _ARM_ARG_MAP
{
    ulong   First;          // the bytes before the first parameter (the this pointer of an object), at the same place in both
    ulong   Count;
    ulong   FormatSize;     // the arguments in the layout of the format, without the return value
    ulong   ArmSize;        // and in the layout of the calling convention
    ARM_ARG Arg[ARM_MAX_PARAMS];
} ARM_ARG_MAP;

static
BOOL
NdrpArmMapArgs(
    PMIDL_STUB_DESC pStubDesc,
    PFORMAT_STRING  pFormat,
    ARM_ARG_MAP *   pMap
    )
/*++

Return Value:

    TRUE where an argument of the procedure is at another place on ARM than in the format, with the map of
    all its arguments; FALSE where none is, or where the procedure is one this does not read.

--*/
{
    PFORMAT_STRING  p = pFormat;
    uchar           HandleType;
    uchar           OldFlags;
    uchar           Oi2Flags;
    ulong           StackSize;
    ulong           NumParams;
    ulong           i;
    ulong           n = 0;
    ulong           Arm;
    BOOL            Moved = FALSE;
    ushort          Attr[ARM_MAX_PARAMS];
    ushort          Offset[ARM_MAX_PARAMS];
    uchar           Align8[ARM_MAX_PARAMS];
    ulong           End;

    HandleType = p[0];
    OldFlags = p[1];
    p += 2;
    if ( OldFlags & ARM_OI_HAS_RPCFLAGS )
        p += 4;
    p += 2;                                     // the procedure number
    StackSize = *(ushort UNALIGNED *)p;
    p += 2;

    if ( HandleType == 0 )
        {
        // an explicit handle: its description
        switch ( *p )
            {
            case FC_BIND_PRIMITIVE :
                p += 4;
                break;
            case FC_BIND_GENERIC :
            case FC_BIND_CONTEXT :
                p += 6;
                break;
            default :
                return FALSE;
            }
        }

    p += 4;                                     // the sizes of the client and server buffers
    Oi2Flags = *p++;
    NumParams = *p++;
    if ( Oi2Flags & ARM_OI2_HAS_EXTENSIONS )
        p += p[0];                              // the extensions, their size first

    if ( NumParams == 0 || NumParams > ARM_MAX_PARAMS )
        return FALSE;

    End = StackSize;
    for ( i = 0; i < NumParams; i++, p += 6 )
        {
        ushort  a = *(ushort UNALIGNED *)p;
        ushort  o = *(ushort UNALIGNED *)(p + 2);

        if ( a & ARM_PARAM_IS_RETURN )
            {
            // the return value is after the arguments
            End = o;
            continue;
            }

        Attr[n] = a;
        Offset[n] = o;
        Align8[n] = 0;

        if ( (a & ARM_PARAM_IS_BASETYPE) && !(a & ARM_PARAM_IS_SIMPLE_REF) )
            {
            switch ( p[4] )
                {
                case FC_HYPER :
                    Align8[n] = 1;
                    break;
                case FC_FLOAT :
                case FC_DOUBLE :
                    // in the floating point registers: not served
                    return FALSE;
                }
            }
        else if ( a & ARM_PARAM_IS_BY_VALUE )
            {
            PFORMAT_STRING t = pStubDesc->pFormatTypes + *(ushort UNALIGNED *)(p + 4);

            switch ( t[0] )
                {
                case FC_STRUCT :
                case FC_PSTRUCT :
                case FC_CSTRUCT :
                case FC_CPSTRUCT :
                case FC_CVSTRUCT :
                case FC_BOGUS_STRUCT :
                    if ( t[1] == 7 )
                        Align8[n] = 1;
                    break;
                case FC_USER_MARSHAL :
                    {
                    ushort MemorySize = *(ushort UNALIGNED *)(t + 4);
                    if ( MemorySize >= 8 && (MemorySize & 7) == 0 )
                        Align8[n] = 1;
                    break;
                    }
                }
            }
        n++;
        }

    if ( n == 0 )
        return FALSE;

    pMap->First = Offset[0];
    pMap->Count = n;
    pMap->FormatSize = End;
    Arm = Offset[0];

    for ( i = 0; i < n; i++ )
        {
        ulong Next = ( i + 1 < n ) ? Offset[i + 1] : End;
        ulong Size;

        if ( Next <= Offset[i] )
            return FALSE;                       // not in the order of the stack: not read here
        Size = ( Next - Offset[i] + 3 ) & ~3;

        if ( Align8[i] )
            Arm = ( Arm + 7 ) & ~7;
        if ( Arm != Offset[i] )
            Moved = TRUE;

        pMap->Arg[i].FormatOffset = Offset[i];
        pMap->Arg[i].ArmOffset = (ushort) Arm;
        pMap->Arg[i].Size = (ushort) Size;
        Arm += Size;
        }
    pMap->ArmSize = Arm;

    return Moved;
}

// (C linkage: declared with the stubless client methods, arm\stblsclt.cxx)
extern "C"
uchar *
NdrpArmClientArgs(
    PMIDL_STUB_DESC pStubDesc,
    PFORMAT_STRING  pFormat,
    uchar *         ArmArgs,
    uchar *         Buffer,
    ulong           BufferSize
    )
/*++

Routine Description:

    The arguments of the caller of a stubless proxy method, r0 - r3 and its stack as one array, in the
    layout of the procedure format.

Return Value:

    Buffer, with the arguments at the offsets of the format, or ArmArgs where they are there already (or
    the buffer is too small for them: the call is then made as before).

--*/
{
    ARM_ARG_MAP Map;
    ulong       i;

    if ( ! NdrpArmMapArgs( pStubDesc, pFormat, &Map ) )
        return ArmArgs;
    if ( Map.FormatSize + sizeof(REGISTER_TYPE) > BufferSize )
        return ArmArgs;

    RtlZeroMemory( Buffer, Map.FormatSize + sizeof(REGISTER_TYPE) );
    RtlCopyMemory( Buffer, ArmArgs, Map.First );
    for ( i = 0; i < Map.Count; i++ )
        RtlCopyMemory( Buffer + Map.Arg[i].FormatOffset, ArmArgs + Map.Arg[i].ArmOffset, Map.Arg[i].Size );

    return Buffer;
}

ulong
NdrpArmServerArgs(
    PMIDL_STUB_DESC pStubDesc,
    PFORMAT_STRING  pFormat,
    uchar *         FormatArgs,
    uchar *         Buffer,
    ulong           BufferSize
    )
/*++

Routine Description:

    The argument block the engine unmarshalled for a server routine, in the layout of the calling
    convention: what Invoke passes in r0 - r3 and on the stack.

Return Value:

    The number of words of the arguments in Buffer, or 0 where the block of the format is to be passed as
    it is.

--*/
{
    ARM_ARG_MAP Map;
    ulong       i;

    if ( ! NdrpArmMapArgs( pStubDesc, pFormat, &Map ) )
        return 0;
    if ( Map.ArmSize > BufferSize )
        return 0;

    RtlZeroMemory( Buffer, Map.ArmSize );
    RtlCopyMemory( Buffer, FormatArgs, Map.First );
    for ( i = 0; i < Map.Count; i++ )
        RtlCopyMemory( Buffer + Map.Arg[i].ArmOffset, FormatArgs + Map.Arg[i].FormatOffset, Map.Arg[i].Size );

    return Map.ArmSize / sizeof(REGISTER_TYPE);
}
