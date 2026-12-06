/*++

Module Name:

    lockc.c

Abstract:

    The spin locks of the ARM64 kernel (the 32-bit port's ke\arm\spinlock.asm,
    KE\MIPS\XXSPINLK.S, in C), the alignment emulation that ARM64 does not
    need, and what a uniprocessor kernel has of the interprocessor interrupt.

    A spin lock of a uniprocessor kernel is the IRQL it is acquired at:
    nothing is stored in the lock. On a multiprocessor the lock is taken by
    an interlocked exchange of its word; that is written here too, though
    the rest of the kernel's ARM64 machine code is uniprocessor only so far
    (ctxswc.c).

Environment:

    Kernel mode only.

--*/

#include "ki.h"

#undef KeAcquireSpinLock
#undef KiAcquireSpinLock
#undef KiReleaseSpinLock
#undef KeTestSpinLock

#if defined(NT_UP)

#define KxAcquireSpinLock(SpinLock)
#define KxReleaseSpinLock(SpinLock)
#define KxTryToAcquireSpinLock(SpinLock) (TRUE)

#else

#define KxAcquireSpinLock(SpinLock)                                           \
    while (InterlockedExchangePointer((PVOID *)(SpinLock), (PVOID)1) != NULL) { \
        while (*(volatile ULONG_PTR *)(SpinLock) != 0) {                      \
            KeYieldProcessor();                                               \
        }                                                                     \
    }

#define KxReleaseSpinLock(SpinLock)                                           \
    InterlockedExchangePointer((PVOID *)(SpinLock), NULL)

#define KxTryToAcquireSpinLock(SpinLock)                                      \
    (InterlockedExchangePointer((PVOID *)(SpinLock), (PVOID)1) == NULL)

#endif


VOID
KeInitializeSpinLock (
    IN PKSPIN_LOCK SpinLock
    )

/*++

Routine Description:

    This function initializes an executive spin lock.

Arguments:

    SpinLock - Supplies a pointer to an executive spin lock.

--*/

{
    *SpinLock = 0;
}


KIRQL
KeAcquireSpinLockRaiseToDpc (
    IN PKSPIN_LOCK SpinLock
    )

/*++

Routine Description:

    This function raises the current IRQL to DISPATCH_LEVEL and acquires the
    specified executive spin lock.

Arguments:

    SpinLock - Supplies a pointer to an executive spin lock.

Return Value:

    The previous IRQL.

--*/

{

    KIRQL OldIrql;

    UNREFERENCED_PARAMETER(SpinLock);

    OldIrql = KeRaiseIrqlToDpcLevel();
    KxAcquireSpinLock(SpinLock);
    return OldIrql;
}


VOID
KeAcquireSpinLock (
    IN PKSPIN_LOCK SpinLock,
    OUT PKIRQL OldIrql
    )

/*++

Routine Description:

    This function raises the current IRQL to DISPATCH_LEVEL and acquires the
    specified executive spin lock (the name the kernel exports for code that
    does not use the macro of its headers).

Arguments:

    SpinLock - Supplies a pointer to an executive spin lock.

    OldIrql - Supplies a pointer to a variable that receives the previous
        IRQL value.

--*/

{
    *OldIrql = KeAcquireSpinLockRaiseToDpc(SpinLock);
}


KIRQL
FASTCALL
KeAcquireSpinLockRaiseToSynch (
    IN PKSPIN_LOCK SpinLock
    )

/*++

Routine Description:

    This function raises the current IRQL to synchronization level and
    acquires the specified executive spin lock.

Arguments:

    SpinLock - Supplies a pointer to an executive spin lock.

Return Value:

    The previous IRQL.

--*/

{

    KIRQL OldIrql;

    UNREFERENCED_PARAMETER(SpinLock);

    OldIrql = KeRaiseIrqlToSynchLevel();
    KxAcquireSpinLock(SpinLock);
    return OldIrql;
}


VOID
KeReleaseSpinLock (
    IN PKSPIN_LOCK SpinLock,
    IN KIRQL NewIrql
    )

/*++

Routine Description:

    This function releases an executive spin lock and lowers the IRQL to its
    previous value.

Arguments:

    SpinLock - Supplies a pointer to an executive spin lock.

    NewIrql - Supplies the previous IRQL value.

--*/

{

    UNREFERENCED_PARAMETER(SpinLock);

    KxReleaseSpinLock(SpinLock);
    KeLowerIrql(NewIrql);
}


BOOLEAN
KeTryToAcquireSpinLock (
    IN PKSPIN_LOCK SpinLock,
    OUT PKIRQL OldIrql
    )

/*++

Routine Description:

    This function raises the current IRQL to DISPATCH_LEVEL and attempts to
    acquire the specified executive spin lock. If the spin lock is already
    owned, then IRQL is restored to its previous value.

Arguments:

    SpinLock - Supplies a pointer to an executive spin lock.

    OldIrql - Supplies a pointer to a variable that receives the previous
        IRQL value.

Return Value:

    TRUE if the spin lock is acquired, FALSE otherwise.

--*/

{

    KIRQL Irql;

    UNREFERENCED_PARAMETER(SpinLock);

    Irql = KeRaiseIrqlToDpcLevel();
    if (KxTryToAcquireSpinLock(SpinLock)) {
        *OldIrql = Irql;
        return TRUE;
    }

    KeLowerIrql(Irql);
    return FALSE;
}


VOID
KeAcquireSpinLockAtDpcLevel (
    IN PKSPIN_LOCK SpinLock
    )

/*++

Routine Description:

    This function acquires a kernel spin lock at the current IRQL.

Arguments:

    SpinLock - Supplies a pointer to a kernel spin lock.

--*/

{

    UNREFERENCED_PARAMETER(SpinLock);

    KxAcquireSpinLock(SpinLock);
}


VOID
KeReleaseSpinLockFromDpcLevel (
    IN PKSPIN_LOCK SpinLock
    )

/*++

Routine Description:

    This function releases a kernel spin lock without lowering the IRQL.

Arguments:

    SpinLock - Supplies a pointer to a kernel spin lock.

--*/

{

    UNREFERENCED_PARAMETER(SpinLock);

    KxReleaseSpinLock(SpinLock);
}

#if !defined(NT_UP)


VOID
KiAcquireSpinLock (
    IN PKSPIN_LOCK SpinLock
    )

{
    KxAcquireSpinLock(SpinLock);
}


VOID
KiReleaseSpinLock (
    IN PKSPIN_LOCK SpinLock
    )

{
    KxReleaseSpinLock(SpinLock);
}


BOOLEAN
KiTryToAcquireSpinLock (
    IN PKSPIN_LOCK SpinLock
    )

{
    return (BOOLEAN)KxTryToAcquireSpinLock(SpinLock);
}


#endif


BOOLEAN
KeTestSpinLock (
    IN PKSPIN_LOCK SpinLock
    )

/*++

Routine Description:

    This function tests whether a spin lock is free, without acquiring it
    (the kernel exports it whichever kernel it is; its own code uses the
    macro on a uniprocessor).

--*/

{
    return (BOOLEAN)(*(volatile ULONG_PTR *)SpinLock == 0);
}


BOOLEAN
KiEmulateReference (
    IN OUT PEXCEPTION_RECORD ExceptionRecord,
    IN OUT PKEXCEPTION_FRAME ExceptionFrame,
    IN OUT PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    This function is called to emulate an unaligned data reference. The
    processor reads and writes unaligned data itself (the alignment check of
    data is off, kearm64.c): the alignment exceptions that are left, of the
    stack pointer, of the program counter and of the exclusive loads and
    stores, are not of a reference that could be done in pieces.

Return Value:

    FALSE: the reference is not emulated.

--*/

{

    UNREFERENCED_PARAMETER(ExceptionRecord);
    UNREFERENCED_PARAMETER(ExceptionFrame);
    UNREFERENCED_PARAMETER(TrapFrame);

    return FALSE;
}

#if defined(NT_UP)


ULONG
KiIpiProcessRequests (
    VOID
    )

/*++

Routine Description:

    This function processes the interprocessor requests of the current
    processor: a uniprocessor kernel has none.

Return Value:

    Zero: no request was processed.

--*/

{
    return 0;
}


VOID
KeIpiInterrupt (
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    The interprocessor interrupt, which a uniprocessor kernel does not get.

--*/

{
    UNREFERENCED_PARAMETER(TrapFrame);
}

#endif
