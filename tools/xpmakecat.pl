#!/usr/bin/perl
# xpmakecat.pl: a security catalog (.cat) of files, as XP's makecat makes one of a catalog definition
# with <hash> members: the SHA-1 of each file, in the trust list Windows keeps catalogs as. Unsigned.
#
#   xpmakecat.pl OUT.cat FILE...
#
# makecat (ds\security\cryptoapi\pkitrust\tools\makecat) is a front end of the catalog functions of
# wintrust.dll (CryptCATCDFOpen ...), which the Wine of the build host does not implement, so it
# cannot be run there. This writes the same structure (pkitrust\mscat32: mscatctl.cpp, meminfo.cpp,
# inddata.cpp), in DER:
#
#   ContentInfo: signedData, version 1, no digest algorithms, no signers, its content
#     a certificate trust list (szOID_CTL):
#       subjectUsage      szOID_CATALOG_LIST
#       listIdentifier    16 bytes
#       thisUpdate
#       subjectAlgorithm  szOID_CATALOG_LIST_MEMBER
#       an entry for each file:
#         subjectIdentifier  the hash in hexadecimal, a Unicode string with its terminator
#         SPC_INDIRECT_DATA  the file as a flat one (SPC_CAB_DATA, the link "<<<Obsolete>>>") and
#                            its SHA-1
#         CAT_MEMBERINFO     the subject type of flat files, {DE351A42-8E59-11D0-8C47-00C04FC295EE},
#                            certificate version 0x200
#
# What it is for: the side by side installer (sxs.dll) wants a catalog beside every manifest, and
# when it verifies one it looks for the SHA-1 of the manifest among the members
# (SxspValidateManifestAgainstCatalog). The catalogs of Windows are signed by Microsoft; these are
# not, which the installer accepts while the system is being set up and at no other time.
#
# Not as makecat's: the list identifier is the head of the first hash (makecat's is a new GUID) and the time
# is that of the newest file, so the same files give the same catalog.
use strict; use warnings;
# (the SHA-1 by sha1sum: the Perl of the build image has no Digest::SHA)
sub sha1file { open(my $p, "-|", "sha1sum", "-b", $_[0]) or die "xpmakecat: sha1sum: $!\n"; my $l = <$p>; close $p; $l =~ /^([0-9a-f]{40})/ or die "xpmakecat: no hash of $_[0]\n"; pack "H*", $1 }

my ($out, @files) = @ARGV;
die "usage: xpmakecat.pl OUT.cat FILE...\n" unless defined $out && @files;

sub len { my $n = shift; return chr $n if $n < 0x80; my $b = ''; while ($n) { $b = chr($n & 0xff) . $b; $n >>= 8 } chr(0x80 | length $b) . $b }
sub tlv { my ($t, $v) = @_; chr($t) . len(length $v) . $v }
sub seq { tlv(0x30, join '', @_) }
sub set { tlv(0x31, join '', @_) }
sub octets { tlv(0x04, $_[0]) }
sub null { "\x05\x00" }
sub integer { my $n = shift; my $b = ''; do { $b = chr($n & 0xff) . $b; $n >>= 8 } while $n; $b = "\0$b" if ord($b) & 0x80; tlv(0x02, $b) }
sub oid {
    my @a = split /\./, shift; my $b = chr($a[0] * 40 + $a[1]);
    for my $n (@a[2 .. $#a]) { my $e = chr($n & 0x7f); $n >>= 7; while ($n) { $e = chr(0x80 | ($n & 0x7f)) . $e; $n >>= 7 } $b .= $e }
    tlv(0x06, $b);
}
sub utf16le { pack 'v*', unpack 'C*', $_[0] }       # (ASCII text)
sub bmp { pack 'n*', unpack 'C*', $_[0] }
sub attribute { seq(oid($_[0]), set($_[1])) }

my (@entry, $newest);
$newest = 0;
for my $f (@files) {
    -f $f or die "xpmakecat: no $f\n";
    my $mt = (stat $f)[9]; $newest = $mt if $mt > $newest;
    my $hash = sha1file($f);
    my $tag = uc unpack 'H*', $hash;
    # SpcIndirectDataContent: { data { type, value }, messageDigest { algorithm, digest } }
    my $link = tlv(0xa2, tlv(0x80, bmp('<<<Obsolete>>>')));
    my $indirect = seq(seq(oid('1.3.6.1.4.1.311.2.1.25'), $link),
                       seq(seq(oid('1.3.14.3.2.26'), null()), octets($hash)));
    # CatMemberInfo: { subject type, certificate version }
    my $member = seq(tlv(0x1e, bmp('{DE351A42-8E59-11D0-8C47-00C04FC295EE}')), integer(0x200));
    push @entry, [$tag, seq(octets(utf16le($tag) . "\0\0"),
                            set(attribute('1.3.6.1.4.1.311.2.1.4', $indirect),
                                attribute('1.3.6.1.4.1.311.12.2.2', $member)))];
}
# (the members by their tags, as mscat32 sorts them)
@entry = sort { $a->[0] cmp $b->[0] } @entry;

my @t = gmtime $newest;
my $utc = sprintf '%02d%02d%02d%02d%02d%02dZ', $t[5] % 100, $t[4] + 1, $t[3], $t[2], $t[1], $t[0];
my $ctl = seq(seq(oid('1.3.6.1.4.1.311.12.1.1')),
              octets(substr(pack("H*", $entry[0][0]), 0, 16)),
              tlv(0x17, $utc),
              seq(oid('1.3.6.1.4.1.311.12.1.2'), null()),
              seq(map { $_->[1] } @entry));
my $signed = seq(integer(1), set(), seq(oid('1.3.6.1.4.1.311.10.1'), tlv(0xa0, $ctl)), set());
my $cat = seq(oid('1.2.840.113549.1.7.2'), tlv(0xa0, $signed));

open(my $o, '>:raw', $out) or die "xpmakecat: $out: $!\n";
print $o $cat; close $o;
