#!/usr/bin/perl
# qnet.pl [LOG]: a network for the guest of a QEMU that has no user-mode network of its own: the
# peer of
#     -netdev socket,id=n0,udp=127.0.0.1:5001,localaddr=127.0.0.1:5002 -device usb-net,netdev=n0
# (QEMU sends each Ethernet frame of the guest as a datagram to port 5001 and takes those sent to
# 5002). It is the gateway 10.0.2.2 of the network 10.0.2.0/24 and answers what a first test of
# TCP/IP needs: ARP for its address, DHCP (the guest is given 10.0.2.15, the gateway as router and
# as DNS server), ICMP echo to its address. Every frame is logged, one line each (LOG, or the
# standard output). Nothing is routed anywhere.
use strict; use warnings;
use IO::Socket::INET;
my $log = \*STDOUT;
if (@ARGV) { open($log, '>>', $ARGV[0]) or die "qnet: $ARGV[0]: $!\n"; }
select((select($log), $| = 1)[0]);
my $in = IO::Socket::INET->new(LocalAddr => '127.0.0.1', LocalPort => 5001, Proto => 'udp') or die "qnet: port 5001: $!\n";
my $to = pack_sockaddr_in(5002, inet_aton('127.0.0.1'));
my $mymac = pack('C6', 0x52, 0x55, 0x0a, 0x00, 0x02, 0x02);
my $myip = pack('C4', 10, 0, 2, 2);
my $guestip = pack('C4', 10, 0, 2, 15);
my $mask = pack('C4', 255, 255, 255, 0);

sub ip { join '.', unpack('C4', $_[0]) }
sub mac { join ':', map { sprintf '%02x', $_ } unpack('C6', $_[0]) }
sub sum {                                       # the Internet checksum of a string
    my $d = shift; $d .= "\0" if length($d) & 1;
    my $s = 0; $s += $_ for unpack('n*', $d);
    $s = ($s & 0xffff) + ($s >> 16) while $s >> 16;
    return ~$s & 0xffff;
}
sub send_frame { my $f = shift; $f .= "\0" x (60 - length $f) if length($f) < 60; send($in, $f, 0, $to); }
sub ipv4 {                                      # an IPv4 packet from this host: protocol, destination, payload
    my ($proto, $dst, $payload, $src) = @_; $src //= $myip;
    my $h = pack('CCnnnCCn', 0x45, 0, 20 + length $payload, 0, 0, 64, $proto, 0) . $src . $dst;
    substr($h, 10, 2) = pack('n', sum($h));
    return $h . $payload;
}

print $log "qnet: gateway ", ip($myip), " (", mac($mymac), "), the guest gets ", ip($guestip), "\n";
while (1) {
    my $f; defined recv($in, $f, 2048, 0) or next;
    next if length($f) < 14;
    my ($dst, $src, $type) = (substr($f, 0, 6), substr($f, 6, 6), unpack('n', substr($f, 12, 2)));
    my $p = substr($f, 14);
    if ($type == 0x0806 && length($p) >= 28) {
        my ($op, $sha, $spa, $tpa) = (unpack('n', substr($p, 6, 2)), substr($p, 8, 6), substr($p, 14, 4), substr($p, 24, 4));
        print $log "arp ", ($op == 1 ? 'who has' : 'reply'), " ", ip($tpa), " from ", ip($spa), " ", mac($sha), "\n";
        if ($op == 1 && $tpa eq $myip) {
            send_frame($sha . $mymac . pack('n', 0x0806) . pack('nnCCn', 1, 0x0800, 6, 4, 2) . $mymac . $myip . $sha . $spa);
            print $log "  answered\n";
        }
        next;
    }
    if ($type != 0x0800 || length($p) < 20) { printf $log "frame type %04x, %d bytes, from %s\n", $type, length $f, mac($src); next; }
    my $ihl = (unpack('C', $p) & 15) * 4;
    my ($proto, $sip, $dip) = (unpack('C', substr($p, 9, 1)), substr($p, 12, 4), substr($p, 16, 4));
    my $d = substr($p, $ihl, unpack('n', substr($p, 2, 2)) - $ihl);
    if ($proto == 1 && length($d) >= 8) {
        my $t = unpack('C', $d);
        print $log "icmp type $t ", ip($sip), " -> ", ip($dip), "\n";
        if ($t == 8 && $dip eq $myip) {
            my $r = pack('CCn', 0, 0, 0) . substr($d, 4);
            substr($r, 2, 2) = pack('n', sum($r));
            send_frame($src . $mymac . pack('n', 0x0800) . ipv4(1, $sip, $r));
            print $log "  echo answered\n";
        }
        next;
    }
    if ($proto == 17 && length($d) >= 8) {
        my ($sp, $dp) = unpack('nn', $d);
        my $u = substr($d, 8);
        if ($dp == 67 && length($u) >= 240) {
            my ($xid, $flags, $chaddr) = (substr($u, 4, 4), substr($u, 10, 2), substr($u, 28, 16));
            my ($mt, $o) = (0, 240);
            while ($o + 1 < length $u) {            # the options: the message type is 53
                my $c = unpack('C', substr($u, $o, 1)); last if $c == 255; if ($c == 0) { $o++; next; }
                my $l = unpack('C', substr($u, $o + 1, 1)); $mt = unpack('C', substr($u, $o + 2, 1)) if $c == 53; $o += 2 + $l;
            }
            print $log "dhcp message $mt from ", mac(substr($chaddr, 0, 6)), "\n";
            my $rt = $mt == 1 ? 2 : $mt == 3 ? 5 : 0;   # DISCOVER: OFFER; REQUEST: ACK
            next unless $rt;
            my $b = pack('CCCC', 2, 1, 6, 0) . $xid . pack('n', 0) . $flags . ("\0" x 4) . $guestip . $myip . ("\0" x 4) . $chaddr . ("\0" x 192) .
                    pack('N', 0x63825363) . pack('CCC', 53, 1, $rt) . pack('CC', 54, 4) . $myip . pack('CCN', 51, 4, 86400) .
                    pack('CC', 1, 4) . $mask . pack('CC', 3, 4) . $myip . pack('CC', 6, 4) . $myip . pack('C', 255);
            my $udp = pack('nnnn', 67, 68, 8 + length $b, 0) . $b;
            send_frame(("\xff" x 6) . $mymac . pack('n', 0x0800) . ipv4(17, "\xff" x 4, $udp));
            print $log "  ", ($rt == 2 ? 'offered' : 'acknowledged'), " ", ip($guestip), "\n";
            next;
        }
        print $log "udp ", ip($sip), ":$sp -> ", ip($dip), ":$dp, ", length($u), " bytes\n";
        next;
    }
    print $log "ip protocol $proto ", ip($sip), " -> ", ip($dip), "\n";
}
