;//
;// The messages of tftp: the texts of the message table of XP SP1's tftp.exe (those common to
;// the TCP/IP commands, 1 to 26, and its own), so that the program prints what that one prints
;// (the tree has no source of it).
;//

MessageId=1 SymbolicName=MSG_1
Language=English
%1:TLOOK returned %2!d!%0
.

MessageId=2 SymbolicName=MSG_2
Language=English
%1:TLI Error %2!d!
.

MessageId=3 SymbolicName=MSG_3
Language=English
poll failed%0
.

MessageId=4 SymbolicName=MSG_4
Language=English
Timeout occurred
.

MessageId=5 SymbolicName=MSG_5
Language=English
t_look returned %1!d!
.

MessageId=6 SymbolicName=MSG_6
Language=English
The network is down
.

MessageId=7 SymbolicName=MSG_7
Language=English
Not super user
.

MessageId=8 SymbolicName=MSG_8
Language=English
GATE Table alloc error%0
.

MessageId=9 SymbolicName=MSG_9
Language=English
GATE Table read error%0
.

MessageId=10 SymbolicName=MSG_10
Language=English
Smart Gateway:    %1%0
.

MessageId=11 SymbolicName=MSG_11
Language=English

Network Address   Gateway Address   Redirect          Life
.

MessageId=12 SymbolicName=MSG_12
Language=English
 %1!d! mins%0
.

MessageId=13 SymbolicName=MSG_13
Language=English
 %1!ld! mins%0
.

MessageId=14 SymbolicName=MSG_14
Language=English
Unable to alloc conn block
.

MessageId=15 SymbolicName=MSG_15
Language=English
Server port %1!d! in use!
.

MessageId=16 SymbolicName=MSG_16
Language=English
Unable to allocate packet
.

MessageId=17 SymbolicName=MSG_17
Language=English

%1 packet, foreign host %2, foreign port %3!d!:
.

MessageId=18 SymbolicName=MSG_18
Language=English
Contents in hex bytes and characters:

.

MessageId=19 SymbolicName=MSG_19
Language=English
Unable to open connection
.

MessageId=20 SymbolicName=MSG_20
Language=English
Unable to fork daemon
.

MessageId=21 SymbolicName=MSG_21
Language=English
Received bad packet. Length = %1!d!
.

MessageId=22 SymbolicName=MSG_22
Language=English
Received bad opcode. Opcode = %1!d!
.

MessageId=23 SymbolicName=MSG_23
Language=English
Error on server : %1
.

MessageId=24 SymbolicName=MSG_24
Language=English
Received packet with unexpected block number. Block number = %1!d!
.

MessageId=25 SymbolicName=MSG_25
Language=English
Received bad initial opcode. Opcode = %1!d!
.

MessageId=26 SymbolicName=MSG_26
Language=English
Bad transfer mode '%1' specified
.

MessageId=10000 SymbolicName=MSG_10000
Language=English
%1: tftp/udp: unknown service
.

MessageId=10001 SymbolicName=MSG_10001
Language=English
%1: don't know host '%2'
.

MessageId=10002 SymbolicName=MSG_10002
Language=English
%1: can't read from local file '%2'
.

MessageId=10003 SymbolicName=MSG_10003
Language=English
%1: can't write to local file '%2'
.

MessageId=10004 SymbolicName=MSG_10004
Language=English
 Connect request failed
.

MessageId=10005 SymbolicName=MSG_10005
Language=English

Transfers files to and from a remote computer running the TFTP service.

TFTP [-i] host [GET | PUT] source [destination]

  -i              Specifies binary image transfer mode (also called
                  octet). In binary image mode the file is moved
                  literally, byte by byte. Use this mode when
                  transferring binary files.
  host            Specifies the local or remote host.
  GET             Transfers the file destination on the remote host to
                  the file source on the local host.
  PUT             Transfers the file source on the local host to
                  the file destination on the remote host.
  source          Specifies the file to transfer.
  destination     Specifies where to transfer the file.

.

MessageId=10006 SymbolicName=MSG_10006
Language=English
tftp_read entered
.

MessageId=10007 SymbolicName=MSG_10007
Language=English
%1: '%2' is a directory!
.

MessageId=10008 SymbolicName=MSG_10008
Language=English
Write error on local file%0
.

MessageId=10009 SymbolicName=MSG_10009
Language=English
tftp_write entered
.

MessageId=10010 SymbolicName=MSG_10010
Language=English
%1: can't open local file '%2'
.

MessageId=10011 SymbolicName=MSG_10011
Language=English
Read error on local file%0
.

MessageId=10012 SymbolicName=MSG_10012
Language=English
print_stats entered
.

MessageId=10013 SymbolicName=MSG_10013
Language=English
Transfer successful: %1!d! bytes in %2!d! second%3, %4!d! bytes/s
.

MessageId=10014 SymbolicName=MSG_10014
Language=English
die entered
.

MessageId=10015 SymbolicName=MSG_10015
Language=English
%1: transfer aborted
.

MessageId=10016 SymbolicName=MSG_10016
Language=English
unable to open file for write%0
.

MessageId=10017 SymbolicName=MSG_10017
Language=English
disk write error occurred%0
.

MessageId=10018 SymbolicName=MSG_10018
Language=English
unable to open file for read%0
.

MessageId=10019 SymbolicName=MSG_10019
Language=English
disk read error occurred%0
.

MessageId=10020 SymbolicName=MSG_10020
Language=English
tftp: WSAStartup:%0
.

