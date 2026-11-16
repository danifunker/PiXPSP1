/*++

Module Name:

    cmwpa.c

Abstract:

    NtLockProductActivationKeys, the service of Windows Product Activation in
    the configuration manager, which XP's source tree does not have: the port
    writes it from XP SP1's ntoskrnl.exe. XP's returns the private version of
    activation (0xE7A) and the safe boot mode, then opens and pins its
    activation key, whose path it keeps encrypted; the port returns the two
    values and pins nothing.

--*/

#include "cmp.h"

extern ULONG InitSafeBootMode;

#define WPA_PRIVATE_VERSION 0xE7A

NTSTATUS
NtLockProductActivationKeys (
    ULONG *pPrivateVer,
    ULONG *pIsSafeMode
    )

/*++

Routine Description:

    This function returns the private version of product activation and
    whether the system is in safe mode.

Arguments:

    pPrivateVer - Supplies an optional pointer to a variable that receives
        the private version of product activation.

    pIsSafeMode - Supplies an optional pointer to a variable that receives
        the safe boot mode of the system.

Return Value:

    STATUS_SUCCESS, or the status of an access violation probing the
    variables of a user mode caller.

--*/

{
    PAGED_CODE();

    try {
        if (ARGUMENT_PRESENT(pPrivateVer)) {
            if (KeGetPreviousMode() != KernelMode) {
                ProbeForWriteUlong(pPrivateVer);
            }

            *pPrivateVer = WPA_PRIVATE_VERSION;
        }

        if (ARGUMENT_PRESENT(pIsSafeMode)) {
            if (KeGetPreviousMode() != KernelMode) {
                ProbeForWriteUlong(pIsSafeMode);
            }

            *pIsSafeMode = InitSafeBootMode;
        }

    } except (EXCEPTION_EXECUTE_HANDLER) {
        return GetExceptionCode();
    }

    return STATUS_SUCCESS;
}
