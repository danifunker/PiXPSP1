// fwpolicy.h: the policy of the PiXP Firewall in the firewall service (fwpolicy.cpp). PiXP: written for the port.

#ifndef _NATHLP_FWPOLICY_H_
#define _NATHLP_FWPOLICY_H_

ULONG
FwPolicyInitialize(
    VOID
    );

VOID
FwPolicyShutdown(
    VOID
    );

// Whether the policy has the firewall on: every connection that can be firewalled then is.
BOOLEAN
FwPolicyFirewallOn(
    VOID
    );

// The ICMP messages the policy lets in (IP_NAT_ICMP_ALLOW_*), on every connection.
DWORD
FwPolicyIcmpFlags(
    VOID
    );

// The open ports given to the driver again (it has been loaded).
VOID
FwPolicyPush(
    VOID
    );

#endif // _NATHLP_FWPOLICY_H_
