/*++

Module Name:

    noenroll.c

Abstract:

    Certificate auto-enrollment is none of winlogon's in Windows XP: the
    winlogon of Windows 2000 this one is made of enrolled certificates itself
    (autoenrl.c, on the certificate services client, certcli.dll), where that
    of XP leaves it to a notification package (pautoenr.dll, under
    Winlogon\Notify) and does not load certcli at all. As XP's, this one has
    no enrollment of its own: what the rest of winlogon calls of autoenrl.c
    (winlogon.c at start, usrpro.c at logon and logoff) does nothing.

--*/

#include "precomp.h"
#pragma hdrstop

VOID
InitializeAutoEnrollmentSupport (
    VOID
    )
{
}

HANDLE
RegisterAutoEnrollmentProcessing (
    IN BOOL fMachineEnrollment,
    IN HANDLE hToken
    )
{
    UNREFERENCED_PARAMETER(fMachineEnrollment);
    UNREFERENCED_PARAMETER(hToken);
    return NULL;
}

BOOL
DeRegisterAutoEnrollment (
    HANDLE hAuto
    )
{
    UNREFERENCED_PARAMETER(hAuto);
    return TRUE;
}
