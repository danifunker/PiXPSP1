#!/usr/bin/perl
# xpnetfw.pl NETRASS.INF: the netrass.inf of the card (XP's, from the CD) as the port installs the firewall
# service, for the PiXP Firewall:
#  - the service SharedAccess starts with the system (XP SP1 starts it when a connection is marked as firewalled
#    or shared; the firewall of the policy is on for every connection, from the first start);
#  - its name says what it is: "PiXP Firewall / Internet Connection Sharing (ICS)";
#  - the policy starts as SP2's netfw.inf leaves it: Remote Assistance is an authorized application in both
#    profiles. The firewall itself is on where the policy says nothing.
# Rewrites NETRASS.INF in place (in the encoding it has) and says what it did; ends with 1 when a line it is to
# change is not there.
use strict; use Encode;
my ($inf) = @ARGV; die "usage: xpnetfw.pl NETRASS.INF\n" unless defined $inf;
open(my $f, '<:raw', $inf) or die "xpnetfw: $inf: $!\n"; my $d; { local $/; $d = <$f> } close $f;
my $u16 = ($d =~ /^\xff\xfe/); $d = $u16 ? decode('UTF-16LE', substr($d, 2)) : decode('cp1252', $d);
if ($d =~ /PiXP Firewall/) { print "already done\n"; exit 0 }
my @in = split /\r?\n/, $d, -1; my @out; my ($sec, %did) = ('');
my $pol = 'Parameters\FirewallPolicy';
# (a percent sign of the text is written twice in an INF)
my $app = '%%windir%%\system32\sessmgr.exe';
for (@in) {
  if (/^\s*\[(.+?)\]/) { $sec = lc $1 }
  if ($sec eq 'svc-sharedaccess' && /^(\s*StartType\s*=\s*)3(.*)$/i) { $_ = "${1}2 ;SERVICE_AUTO_START (PiXP Firewall)"; $did{start} = 1 }
  if (/^(\s*Svc-SharedAccess-DispName\s*=\s*)"/i) { $_ = "$1\"PiXP Firewall / Internet Connection Sharing (ICS)\""; $did{name} = 1 }
  push @out, $_;
  if ($sec eq 'reg-sharedaccess-params' && /^\s*\[/ && !$did{reg}++) {
    for my $p ('DomainProfile', 'StandardProfile') {
      push @out, "HKR, \"$pol\\$p\\AuthorizedApplications\\List\", \"$app\", 0x00000000, \"$app:*:Enabled:\@xpsp2res.dll,-22019\"";
    }
  }
}
my @miss = grep { !$did{$_} } qw(start name reg);
if (@miss) { print "not changed, no line for: @miss\n"; exit 1 }
$d = join("\r\n", @out);
open($f, '>:raw', $inf) or die "xpnetfw: $inf: $!\n"; print $f ($u16 ? "\xff\xfe" . encode('UTF-16LE', $d) : encode('cp1252', $d)); close $f;
print "the service starts with the system, is named for the PiXP Firewall, and the policy has its defaults\n";
