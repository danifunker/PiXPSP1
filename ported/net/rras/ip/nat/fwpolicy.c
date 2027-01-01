// fwpolicy.c: the open ports of the PiXP Firewall (net\inc\ipnatfw.h). PiXP: written for the port.
//
// The list is small and is read only for a packet that arrives unasked on a firewalled interface: a packet of
// a session that exists never comes here. One spin lock guards it; it is taken last, with the lock of the
// interface held by the caller.

#include "precomp.h"
#pragma hdrstop

static KSPIN_LOCK NatFwPolicyLock;
static PIP_NAT_FW_RULE NatFwRules;
static ULONG NatFwRuleCount;

// The same count for a look without the lock: whether there is any open port at all.
ULONG NatFwPolicyRuleCount = 0;

#define NAT_TAG_FWPOLICY    'FtaN'

VOID
NatInitializeFwPolicy(
    VOID
    )
{
    KeInitializeSpinLock(&NatFwPolicyLock);
    NatFwRules = NULL;
    NatFwRuleCount = 0;
    NatFwPolicyRuleCount = 0;
}

VOID
NatShutdownFwPolicy(
    VOID
    )
{
    KIRQL Irql;
    PIP_NAT_FW_RULE Old;

    KeAcquireSpinLock(&NatFwPolicyLock, &Irql);
    Old = NatFwRules;
    NatFwRules = NULL;
    NatFwRuleCount = 0;
    NatFwPolicyRuleCount = 0;
    KeReleaseSpinLock(&NatFwPolicyLock, Irql);
    if (Old != NULL) { ExFreePool(Old); }
}

// The list the service gives replaces the one in use. An empty list is a firewall with no exception.
NTSTATUS
NatSetFwPolicy(
    PIP_NAT_FW_POLICY Policy,
    ULONG Length
    )
{
    KIRQL Irql;
    PIP_NAT_FW_RULE New = NULL, Old;
    ULONG Count, i;

    if (Length < (ULONG)FIELD_OFFSET(IP_NAT_FW_POLICY, Rules)) { return STATUS_INVALID_BUFFER_SIZE; }
    if (Policy->Version != IP_NAT_FW_POLICY_VERSION) { return STATUS_REVISION_MISMATCH; }
    Count = Policy->RuleCount;
    if (Count > IP_NAT_FW_MAX_RULES) { return STATUS_INVALID_PARAMETER; }
    if (Length < IP_NAT_FW_POLICY_SIZE(Count)) { return STATUS_INVALID_BUFFER_SIZE; }
    for (i = 0; i < Count; i++) {
        if (Policy->Rules[i].Protocol != NAT_PROTOCOL_TCP && Policy->Rules[i].Protocol != NAT_PROTOCOL_UDP) {
            return STATUS_INVALID_PARAMETER;
        }
        if (Policy->Rules[i].Scope > IP_NAT_FW_SCOPE_RANGE || Policy->Rules[i].Port == 0) {
            return STATUS_INVALID_PARAMETER;
        }
    }
    if (Count != 0) {
        New = ExAllocatePoolWithTag(NonPagedPool, Count * sizeof(IP_NAT_FW_RULE), NAT_TAG_FWPOLICY);
        if (New == NULL) { return STATUS_INSUFFICIENT_RESOURCES; }
        RtlCopyMemory(New, Policy->Rules, Count * sizeof(IP_NAT_FW_RULE));
    }
    KeAcquireSpinLock(&NatFwPolicyLock, &Irql);
    Old = NatFwRules;
    NatFwRules = New;
    NatFwRuleCount = Count;
    NatFwPolicyRuleCount = Count;
    KeReleaseSpinLock(&NatFwPolicyLock, Irql);
    if (Old != NULL) { ExFreePool(Old); }
    return STATUS_SUCCESS;
}

// Whether the policy lets a packet from SourceAddress reach Port (both in network order) on this interface.
// Called at dispatch level with the lock of the interface held: its addresses stay as they are.
BOOLEAN
NatFwPolicyAllows(
    PNAT_INTERFACE Interfacep,
    UCHAR Protocol,
    USHORT Port,
    ULONG SourceAddress
    )
{
    BOOLEAN Allowed = FALSE;
    ULONG i, j;
    PIP_NAT_FW_RULE Rule;

    KeAcquireSpinLockAtDpcLevel(&NatFwPolicyLock);
    for (i = 0; i < NatFwRuleCount && !Allowed; i++) {
        Rule = &NatFwRules[i];
        if (Rule->Port != Port || Rule->Protocol != Protocol) { continue; }
        switch (Rule->Scope) {
            case IP_NAT_FW_SCOPE_ANY:
                Allowed = TRUE;
                break;
            case IP_NAT_FW_SCOPE_RANGE:
                Allowed = (BOOLEAN)((SourceAddress & Rule->Mask) == (Rule->Address & Rule->Mask));
                break;
            case IP_NAT_FW_SCOPE_LOCAL_SUBNET:
                for (j = 0; j < Interfacep->AddressCount; j++) {
                    ULONG Mask = Interfacep->AddressArray[j].Mask;
                    // (an address without a mask names no subnet)
                    if (Mask != 0 &&
                        (SourceAddress & Mask) == (Interfacep->AddressArray[j].Address & Mask)) {
                        Allowed = TRUE;
                        break;
                    }
                }
                break;
        }
    }
    KeReleaseSpinLockFromDpcLevel(&NatFwPolicyLock);
    return Allowed;
}
