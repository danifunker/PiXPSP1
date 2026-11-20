;//
;// The messages of route: the texts of the message table of XP SP1's route.exe, so that the
;// program prints what that one prints (the tree has no source of it).
;//

MessageId=10000 SymbolicName=MSG_10000
Language=English
Network Destination        Netmask          Gateway       Interface  Metric
.

MessageId=10003 SymbolicName=MSG_10003
Language=English
%1: bad destination address %2
.

MessageId=10004 SymbolicName=MSG_10004
Language=English
%1: bad gateway address %2
.

MessageId=10005 SymbolicName=MSG_10005
Language=English
%1: bad argument %2
.

MessageId=10006 SymbolicName=MSG_10006
Language=English
%1: Windows Sockets initialization failed: %2!d!
.

MessageId=10007 SymbolicName=MSG_10007
Language=English
%1: can't load DLL: %2, error = %3!d!
.

MessageId=10008 SymbolicName=MSG_10008
Language=English
%1: DLL error %3!d! in DLL %2
.

MessageId=10009 SymbolicName=MSG_10009
Language=English
%1: Out of memory
.

MessageId=10010 SymbolicName=MSG_10010
Language=English
The route specified was not found.
.

MessageId=10011 SymbolicName=MSG_10011
Language=English
  %1!15s!  %2!15s!  %3!15s!  %4!15s!  %5!1u!
.

MessageId=10012 SymbolicName=MSG_10012
Language=English
%1: bad netmask value %2
.

MessageId=10013 SymbolicName=MSG_10013
Language=English
The interface failed to initialize: %1!u!
.

MessageId=10014 SymbolicName=MSG_10014
Language=English
The route addition failed: %1
.

MessageId=10015 SymbolicName=MSG_10015
Language=English
The route deletion failed: %1
.

MessageId=10016 SymbolicName=MSG_10016
Language=English
The route flush failed: %1
.

MessageId=10017 SymbolicName=MSG_10017
Language=English
The route change failed: %1
.

MessageId=10018 SymbolicName=MSG_10018
Language=English
Cannot print route table: %1
.

MessageId=10019 SymbolicName=MSG_10019
Language=English
The route was added successfully, but could not be made persistent: %1!u!
.

MessageId=10020 SymbolicName=MSG_10020
Language=English
===========================================================================
Active Routes:
.

MessageId=10021 SymbolicName=MSG_10021
Language=English
Persistent Routes:
.

MessageId=10022 SymbolicName=MSG_10022
Language=English
  %1!15s!  %2!15s!  %3!15s!  %4!6s!
.

MessageId=10023 SymbolicName=MSG_10023
Language=English
  Network Address          Netmask  Gateway Address  Metric
.

MessageId=10024 SymbolicName=MSG_10024
Language=English
  Unable to access persistent routes: %1
.

MessageId=10025 SymbolicName=MSG_10025
Language=English
  None
.

MessageId=10026 SymbolicName=MSG_10026
Language=English
No matching active route was found. A matching persistent route was deleted.
.

MessageId=10027 SymbolicName=MSG_10027
Language=English

Manipulates network routing tables.

ROUTE [-f] [-p] [command [destination]
                  [MASK netmask]  [gateway] [METRIC metric]  [IF interface]

  -f           Clears the routing tables of all gateway entries.  If this is
               used in conjunction with one of the commands, the tables are
               cleared prior to running the command.
  -p           When used with the ADD command, makes a route persistent across
               boots of the system. By default, routes are not preserved
               when the system is restarted. Ignored for all other commands, 
               which always affect the appropriate persistent routes. This 
               option is not supported in Windows 95.
  command      One of these:
                 PRINT     Prints  a route
                 ADD       Adds    a route
                 DELETE    Deletes a route
                 CHANGE    Modifies an existing route	
  destination  Specifies the host.
  MASK         Specifies that the next parameter is the 'netmask' value.
  netmask      Specifies a subnet mask value for this route entry.
               If not specified, it defaults to 255.255.255.255.
  gateway      Specifies gateway.
  interface    the interface number for the specified route.
  METRIC       specifies the metric, ie. cost for the destination.

All symbolic names used for destination are looked up in the network database
file NETWORKS. The symbolic names for gateway are looked up in the host name
database file HOSTS.

If the command is PRINT or DELETE. Destination or gateway can be a wildcard,
(wildcard is specified as a star '*'), or the gateway argument may be omitted.

If Dest contains a * or ?, it is treated as a shell pattern, and only
matching destination routes are printed. The '*' matches any string,
and '?' matches any one char. Examples: 157.*.1, 157.*, 127.*, *224*.
.

MessageId=10028 SymbolicName=MSG_10028
Language=English
Deleting Route %1!s! failed.
.

MessageId=10029 SymbolicName=MSG_10029
Language=English
%1: bad metric value %2
.

MessageId=10030 SymbolicName=MSG_10030
Language=English
Could not find route to CHANGE.
.

MessageId=10031 SymbolicName=MSG_10031
Language=English
Diagnostic Notes:
    Invalid MASK generates an error, that is when (DEST & MASK) != DEST.
    Example> route ADD 157.0.0.0 MASK 155.0.0.0 157.55.80.1 IF 1
             The route addition failed: The specified mask parameter is invalid. (Destination & Mask) != Destination.

Examples:

    > route PRINT
    > route ADD 157.0.0.0 MASK 255.0.0.0  157.55.80.1 METRIC 3 IF 2
             destination^      ^mask      ^gateway     metric^    ^
                                                         Interface^
      If IF is not given, it tries to find the best interface for a given 
      gateway.
    > route PRINT
    > route PRINT 157*          .... Only prints those matching 157*
    > route CHANGE 157.0.0.0 MASK 255.0.0.0 157.55.80.5 METRIC 2 IF 2
    
      CHANGE is used to modify gateway and/or metric only.
    > route PRINT
    > route DELETE 157.0.0.0
    > route PRINT
.

MessageId=10032 SymbolicName=MSG_10032
Language=English

.

MessageId=10033 SymbolicName=MSG_10033
Language=English
%1: bad interface index %2
.

MessageId=10034 SymbolicName=MSG_10034
Language=English
===========================================================================
Interface List
.

MessageId=10035 SymbolicName=MSG_10035
Language=English
===========================================================================
.

MessageId=10036 SymbolicName=MSG_10036
Language=English
===========================================================================
.

MessageId=10037 SymbolicName=MSG_10037
Language=English
Default Gateway: %1!17s!
.

MessageId=10038 SymbolicName=MSG_10038
Language=English
The specified destination parameter is invalid.
.

MessageId=10039 SymbolicName=MSG_10039
Language=English
The specified gateway parameter is invalid.
.

MessageId=10040 SymbolicName=MSG_10040
Language=English
The specified mask parameter is invalid. (Destination & Mask) != Destination.
.

MessageId=10041 SymbolicName=MSG_10041
Language=English
Either the interface index is wrong or the gateway does not lie on the same network as the interface. Check the IP Address Table for the machine.
.

