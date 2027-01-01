// fwpolicy.h: the open ports of the PiXP Firewall in the driver (net\inc\ipnatfw.h). PiXP: written for the port.

#ifndef _NAT_FWPOLICY_H_
#define _NAT_FWPOLICY_H_

extern ULONG NatFwPolicyRuleCount;

VOID
NatInitializeFwPolicy(
    VOID
    );

VOID
NatShutdownFwPolicy(
    VOID
    );

NTSTATUS
NatSetFwPolicy(
    PIP_NAT_FW_POLICY Policy,
    ULONG Length
    );

BOOLEAN
NatFwPolicyAllows(
    PNAT_INTERFACE Interfacep,
    UCHAR Protocol,
    USHORT Port,
    ULONG SourceAddress
    );

#endif // _NAT_FWPOLICY_H_
