;//
;// The messages of arp: the texts of the message table of XP SP1's arp.exe, so that the
;// program prints what that one prints (the tree has no source of it).
;//

MessageId=10000 SymbolicName=MSG_10000
Language=English

Displays and modifies the IP-to-Physical address translation tables used by
address resolution protocol (ARP).

ARP -s inet_addr eth_addr [if_addr]
ARP -d inet_addr [if_addr]
ARP -a [inet_addr] [-N if_addr]

  -a            Displays current ARP entries by interrogating the current
                protocol data.  If inet_addr is specified, the IP and Physical
                addresses for only the specified computer are displayed.  If
                more than one network interface uses ARP, entries for each ARP
                table are displayed.
  -g            Same as -a.
  inet_addr     Specifies an internet address.
  -N if_addr    Displays the ARP entries for the network interface specified
                by if_addr.
  -d            Deletes the host specified by inet_addr. inet_addr may be 
                wildcarded with * to delete all hosts.
  -s            Adds the host and associates the Internet address inet_addr
                with the Physical address eth_addr.  The Physical address is
                given as 6 hexadecimal bytes separated by hyphens. The entry
                is permanent.
  eth_addr      Specifies a physical address.
  if_addr       If present, this specifies the Internet address of the
                interface whose address translation table should be modified.
                If not present, the first applicable interface will be used.
Example:
  > arp -s 157.55.85.212   00-aa-00-62-c6-09  .... Adds a static entry.
  > arp -a                                    .... Displays the arp table.
.

MessageId=10001 SymbolicName=MSG_10001
Language=English
ARP: bad IP address: %2.
.

MessageId=10002 SymbolicName=MSG_10002
Language=English
ARP: bad argument: %2
.

MessageId=10003 SymbolicName=MSG_10003
Language=English

Interface: %1
  Internet Address      Physical Address      Type
.

MessageId=10004 SymbolicName=MSG_10004
Language=English
ARP: not enough memory
.

MessageId=10005 SymbolicName=MSG_10005
Language=English
other%0
.

MessageId=10006 SymbolicName=MSG_10006
Language=English
invalid%0
.

MessageId=10007 SymbolicName=MSG_10007
Language=English
dynamic%0
.

MessageId=10008 SymbolicName=MSG_10008
Language=English
static%0
.

MessageId=10009 SymbolicName=MSG_10009
Language=English
ARP: Windows Sockets initialization failed: %2!d!
.

MessageId=10010 SymbolicName=MSG_10010
Language=English
ARP: can't load DLL: %2, error = %3!d!
.

MessageId=10011 SymbolicName=MSG_10011
Language=English
ARP: DLL error %3!d! in %2
.

MessageId=10012 SymbolicName=MSG_10012
Language=English
The specified entry was not found
.

MessageId=10013 SymbolicName=MSG_10013
Language=English
  %1!-20s!  %2!-20s!  %3!-10s!
.

MessageId=10014 SymbolicName=MSG_10014
Language=English
The interface failed to initialize: %1!u!
.

MessageId=10015 SymbolicName=MSG_10015
Language=English
Unable to retrieve ARP information: %1!u!
.

MessageId=10016 SymbolicName=MSG_10016
Language=English
The ARP entry addition failed: %1!u!
.

MessageId=10017 SymbolicName=MSG_10017
Language=English
The ARP entry deletion failed: %1!u!
.

MessageId=10018 SymbolicName=MSG_10018
Language=English
No ARP Entries Found
.

MessageId=10019 SymbolicName=MSG_10019
Language=English
Unknown -%0
.

