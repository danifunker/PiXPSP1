// ipnatfw.h: the ports the PiXP Firewall lets in, as the firewall service (ipnathlp.dll) gives them to the
// driver (ipnat.sys). PiXP: written for the port.
//
// XP SP1's firewall is per connection: an interface in firewall mode drops what comes in unasked, and lets in
// only what a port mapping of that connection names. The firewall of SP2 has one policy for all connections
// (the programming interface in hnetcfg.dll keeps it in the registry), with exceptions that can be limited to
// where a packet comes from: the local subnet, or a list of addresses. That limit is what the driver lacked.
// The service gives it the whole list of open ports in one call; the driver asks the list about a TCP or UDP
// packet that arrives on a firewalled interface and belongs to no session and no port mapping.

#ifndef _IPNATFW_H_
#define _IPNATFW_H_

// (after the 29 codes of ipnat.h, with room left)
#define IOCTL_IP_NAT_SET_FW_POLICY \
    _IP_NAT_CTL_CODE(48, METHOD_BUFFERED, FILE_WRITE_ACCESS)

#define IP_NAT_FW_POLICY_VERSION    1

// Who may reach a port.
#define IP_NAT_FW_SCOPE_ANY             0
#define IP_NAT_FW_SCOPE_LOCAL_SUBNET    1   // a subnet of the interface the packet arrived on
#define IP_NAT_FW_SCOPE_RANGE           2   // Address and Mask

// One opening. A port that is open to a list of several ranges has one rule for each.
// Port, Address and Mask are in network order.
typedef struct _IP_NAT_FW_RULE {
    UCHAR Protocol;             // NAT_PROTOCOL_TCP or NAT_PROTOCOL_UDP
    UCHAR Scope;
    USHORT Port;
    ULONG Address;
    ULONG Mask;
} IP_NAT_FW_RULE, *PIP_NAT_FW_RULE;

// The input of IOCTL_IP_NAT_SET_FW_POLICY: the whole list, which replaces the one before.
typedef struct _IP_NAT_FW_POLICY {
    ULONG Version;
    ULONG RuleCount;
    IP_NAT_FW_RULE Rules[1];
} IP_NAT_FW_POLICY, *PIP_NAT_FW_POLICY;

#define IP_NAT_FW_POLICY_SIZE(n) \
    (FIELD_OFFSET(IP_NAT_FW_POLICY, Rules) + (n) * sizeof(IP_NAT_FW_RULE))

#define IP_NAT_FW_MAX_RULES     4096

#endif // _IPNATFW_H_
