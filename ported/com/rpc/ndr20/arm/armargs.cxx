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

    A float or double passed by value is in the floating point registers (s0 - s15, d0 - d7: the next free
    register of its kind, a float filling a gap a double left), and on the stack once one has not found a
    register; it takes none of r0 - r3. The stubless client method saves d0 - d7 and the server call loads
    them (arm\stubless.asm). Until 2026-11-27 a procedure with such an argument was left as it was, its
    arguments read from the places of the format. Not done: a float or double as the return value of a
    server routine (d0 after the call is not kept).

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
    ushort  FpOffset;       // in the block of d0 - d7 where it is in a floating point register, or ARM_NOT_FP
} ARM_ARG;

#define ARM_NOT_FP                  0xFFFF

typedef struct _ARM_ARG_MAP
{
    ulong   First;          // the bytes before the first parameter (the this pointer of an object), at the same place in both
    ulong   Count;
    ulong   FormatSize;     // the arguments in the layout of the format, without the return value
    ulong   ArmSize;        // and in the layout of the calling convention
    BOOL    HasFp;          // an argument is in a floating point register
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
    uchar           Fp[ARM_MAX_PARAMS];         // 1 a float, 2 a double, by value
    ulong           End;
    ulong           Core;                       // the bytes of r0 - r3 taken
    ulong           Stack;                      // the next byte of the stack, in the array of r0 - r3 and the stack
    ulong           SRegs = 0;                  // s0 - s15 taken, a bit each
    BOOL            FpOnStack = FALSE;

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
        Fp[n] = 0;

        if ( (a & ARM_PARAM_IS_BASETYPE) && !(a & ARM_PARAM_IS_SIMPLE_REF) )
            {
            switch ( p[4] )
                {
                case FC_HYPER :
                    Align8[n] = 1;
                    break;
                case FC_FLOAT :
                    Fp[n] = 1;
                    break;
                case FC_DOUBLE :
                    Fp[n] = 2;
                    break;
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
    pMap->HasFp = FALSE;
    Core = Offset[0];
    Stack = 4 * sizeof(REGISTER_TYPE);
    if ( Core > Stack )
        return FALSE;

    for ( i = 0; i < n; i++ )
        {
        ulong Next = ( i + 1 < n ) ? Offset[i + 1] : End;
        ulong Size;

        if ( Next <= Offset[i] )
            return FALSE;                       // not in the order of the stack: not read here
        Size = ( Next - Offset[i] + 3 ) & ~3;

        pMap->Arg[i].FormatOffset = Offset[i];
        pMap->Arg[i].Size = (ushort) Size;
        pMap->Arg[i].FpOffset = ARM_NOT_FP;

        if ( Fp[i] )
            {
            Moved = TRUE;
            if ( ! FpOnStack )
                {
                ulong r;

                if ( Fp[i] == 1 )
                    {
                    for ( r = 0; r < 16 && (SRegs & (1 << r)); r++ )
                        ;
                    if ( r < 16 )
                        {
                        SRegs |= 1 << r;
                        pMap->Arg[i].FpOffset = (ushort)(r * 4);
                        }
                    }
                else
                    {
                    for ( r = 0; r < 16 && (SRegs & (3 << r)); r += 2 )
                        ;
                    if ( r < 16 )
                        {
                        SRegs |= 3 << r;
                        pMap->Arg[i].FpOffset = (ushort)(r * 4);
                        }
                    }

                if ( pMap->Arg[i].FpOffset != ARM_NOT_FP )
                    {
                    pMap->Arg[i].ArmOffset = 0;
                    pMap->HasFp = TRUE;
                    continue;
                    }
                FpOnStack = TRUE;               // and every float and double after it
                }

            if ( Fp[i] == 2 )
                Stack = ( Stack + 7 ) & ~7;
            pMap->Arg[i].ArmOffset = (ushort) Stack;
            Stack += Size;
            continue;
            }

        if ( Align8[i] )
            Core = ( Core + 7 ) & ~7;

        if ( Core < 4 * sizeof(REGISTER_TYPE) && Core + Size <= 4 * sizeof(REGISTER_TYPE) )
            {
            Arm = Core;
            Core += Size;
            }
        else if ( Core < 4 * sizeof(REGISTER_TYPE) && Stack == 4 * sizeof(REGISTER_TYPE) )
            {
            // in the last registers and on the stack after them
            Arm = Core;
            Stack = Core + Size;
            Core = 4 * sizeof(REGISTER_TYPE);
            }
        else
            {
            Core = 4 * sizeof(REGISTER_TYPE);
            if ( Align8[i] )
                Stack = ( Stack + 7 ) & ~7;
            Arm = Stack;
            Stack += Size;
            }

        if ( Arm != Offset[i] )
            Moved = TRUE;
        pMap->Arg[i].ArmOffset = (ushort) Arm;
        }
    pMap->ArmSize = ( Stack > 4 * sizeof(REGISTER_TYPE) ) ? Stack : Core;

    return Moved;
}

// (C linkage: declared with the stubless client methods, arm\stblsclt.cxx)
extern "C"
uchar *
NdrpArmClientArgs(
    PMIDL_STUB_DESC pStubDesc,
    PFORMAT_STRING  pFormat,
    uchar *         ArmArgs,
    uchar *         FpRegs,
    uchar *         Buffer,
    ulong           BufferSize
    )
/*++

Routine Description:

    The arguments of the caller of a stubless proxy method, r0 - r3 and its stack as one array, and d0 - d7
    as it had them (FpRegs), in the layout of the procedure format.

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
    if ( Map.HasFp && FpRegs == NULL )
        return ArmArgs;

    RtlZeroMemory( Buffer, Map.FormatSize + sizeof(REGISTER_TYPE) );
    RtlCopyMemory( Buffer, ArmArgs, Map.First );
    for ( i = 0; i < Map.Count; i++ )
        {
        if ( Map.Arg[i].FpOffset != ARM_NOT_FP )
            RtlCopyMemory( Buffer + Map.Arg[i].FormatOffset, FpRegs + Map.Arg[i].FpOffset, Map.Arg[i].Size );
        else
            RtlCopyMemory( Buffer + Map.Arg[i].FormatOffset, ArmArgs + Map.Arg[i].ArmOffset, Map.Arg[i].Size );
        }

    return Buffer;
}

ulong
NdrpArmServerArgs(
    PMIDL_STUB_DESC pStubDesc,
    PFORMAT_STRING  pFormat,
    uchar *         FormatArgs,
    uchar *         Buffer,
    ulong           BufferSize,
    uchar *         FpRegs,
    BOOL *          pHasFp
    )
/*++

Routine Description:

    The argument block the engine unmarshalled for a server routine, in the layout of the calling
    convention: what Invoke passes in r0 - r3 and on the stack, and in FpRegs (64 bytes) what it loads
    into d0 - d7 where *pHasFp is set.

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

    *pHasFp = Map.HasFp;
    RtlZeroMemory( FpRegs, 64 );
    RtlZeroMemory( Buffer, Map.ArmSize );
    RtlCopyMemory( Buffer, FormatArgs, Map.First );
    for ( i = 0; i < Map.Count; i++ )
        {
        if ( Map.Arg[i].FpOffset != ARM_NOT_FP )
            RtlCopyMemory( FpRegs + Map.Arg[i].FpOffset, FormatArgs + Map.Arg[i].FormatOffset, Map.Arg[i].Size );
        else
            RtlCopyMemory( Buffer + Map.Arg[i].ArmOffset, FormatArgs + Map.Arg[i].FormatOffset, Map.Arg[i].Size );
        }

    // (at least one word: 0 says that the block of the format is to be passed as it is)
    return Map.ArmSize ? Map.ArmSize / sizeof(REGISTER_TYPE) : 1;
}
