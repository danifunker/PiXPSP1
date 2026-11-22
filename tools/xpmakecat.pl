#!/usr/bin/perl
# xpmakecat.pl: a security catalog (.cat) of files, as XP's makecat makes one of a catalog definition
# with <hash> members: the hash of each file, in the trust list Windows keeps catalogs as; unsigned, or
# signed with a key and certificate of the caller (the port's test root: build/make-xpsetupcard.sh).
#
#   xpmakecat.pl [-osattr 2:5.1] [-sign KEY.pem CERT.der [CERT.der...]] OUT.cat FILE...
#
# makecat (ds\security\cryptoapi\pkitrust\tools\makecat) is a front end of the catalog functions of
# wintrust.dll (CryptCATCDFOpen ...), which the Wine of the build host does not implement, so it
# cannot be run there. This writes the same structure (pkitrust\mscat32: mscatctl.cpp, meminfo.cpp,
# inddata.cpp), in DER, as the catalogs of the XP CD have it (nt5inf.cat, read with openssl asn1parse):
#
#   ContentInfo: signedData, version 1, the digest algorithm of the signer (none unsigned), its content
#     a certificate trust list (szOID_CTL):
#       subjectUsage      szOID_CATALOG_LIST
#       listIdentifier    16 bytes
#       thisUpdate
#       subjectAlgorithm  szOID_CATALOG_LIST_MEMBER
#       an entry for each file:
#         subjectIdentifier  the hash in hexadecimal, a Unicode string with its terminator
#         SPC_INDIRECT_DATA  for a PE image: SPC_PE_IMAGE_DATA (flags 0xA0, the link "<<<Obsolete>>>")
#                            and the Authenticode hash of the image (below); for any other file: the
#                            file as a flat one (SPC_CAB_DATA, the same link) and its SHA-1
#         CAT_MEMBERINFO     the subject type, of PE images {C689AAB8-8E78-11D0-8C47-00C04FC295EE}, of
#                            flat files {DE351A42-8E59-11D0-8C47-00C04FC295EE}; certificate version 0x200
#       with -osattr, the extension szOID_CATALOG_NAME_VALUE: the catalog's attribute OSAttr, the
#         versions of Windows it is for ("2:5.1": NT 5.1), which the driver policy of softpub checks
#         (drvprov.cpp, _CheckVersionAttributeNEW)
#     with -sign: the certificates, and a signer (PKCS #7 SignerInfo, version 1): the issuer and serial
#     number of the first certificate, SHA-1, the authenticated attributes contentType (szOID_CTL) and
#     messageDigest (the SHA-1 of the content octets of the trust list, without its tag and length, as
#     crypt32 hashes an inner content that is not szOID_RSA_data), and their RSA signature (openssl).
#
# The hash of a PE image is the one catadmin computes (mscat32\catadnew.cpp,
# CryptCATAdminCalcHashFromFileHandle: the PE subject interface package at certificate version 2,
# mssip32\peimage2.cpp imagehack_AuImageGetDigestStream and sipobjpe.cpp GetDigestStream): the whole
# file but the checksum, the entry of the security directory and the certificates it points at, and
# then as many zero bytes as round the file's length up to a multiple of 8.
#
# What it is for: the side by side installer (sxs.dll) wants a catalog beside every manifest
# (SxspValidateManifestAgainstCatalog: the SHA-1 of the manifest among the members); GUI setup
# installs the product catalogs (syssetup [ProductCatalogsToInstall]) and verifies syssetup.inf against
# nt5inf.cat, and setupapi checks the files it copies against them.
#
# Not as makecat's: the list identifier is the head of the first hash (makecat's is a new GUID) and the time
# is that of the newest file, so the same files give the same catalog.
use strict; use warnings;
use File::Temp qw(tempdir tempfile);
# (the SHA-1 by Digest::SHA, or by sha1sum where Perl has no Digest::SHA: the Perl of the build image)
my $have_sha = eval { require Digest::SHA; 1 };
sub sha1 {
    return Digest::SHA::sha1($_[0]) if $have_sha;
    my ($fh, $fn) = tempfile(UNLINK => 1); binmode $fh; print $fh $_[0]; close $fh;
    open(my $p, "-|", "sha1sum", "-b", $fn) or die "xpmakecat: sha1sum: $!\n"; my $l = <$p>; close $p;
    $l =~ /^([0-9a-f]{40})/ or die "xpmakecat: no hash\n"; pack "H*", $1;
}

my ($osattr, $key, @certs);
while (@ARGV && $ARGV[0] =~ /^-/) {
    my $o = shift;
    if ($o eq '-osattr') { $osattr = shift }
    elsif ($o eq '-sign') { $key = shift; push @certs, shift while @ARGV > 2 && $ARGV[0] =~ /\.(der|cer)$/i }
    else { die "xpmakecat: unknown option $o\n" }
}
my ($out, @files) = @ARGV;
die "usage: xpmakecat.pl [-osattr 2:5.1] [-sign KEY.pem CERT.der...] OUT.cat FILE...\n" unless defined $out && @files;
die "xpmakecat: -sign needs a certificate\n" if defined $key && !@certs;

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
# (DER: the element at an offset, as [tag, header length, content length])
sub der_at {
    my ($d, $p) = @_; my $t = ord substr($d, $p, 1); my $l = ord substr($d, $p + 1, 1); my $h = 2;
    if ($l & 0x80) { my $k = $l & 0x7f; $l = 0; $l = ($l << 8) | ord substr($d, $p + 2 + $_, 1) for 0 .. $k - 1; $h += $k }
    ($t, $h, $l);
}

sub slurp { open(my $f, '<:raw', $_[0]) or die "xpmakecat: $_[0]: $!\n"; local $/; my $d = <$f>; close $f; $d }

# the Authenticode hash of a PE image (see above), or undef for a file that is no such image
sub pe_hash {
    my $d = shift;
    return undef unless length($d) >= 0x40 && substr($d, 0, 2) eq 'MZ';
    my $pe = unpack 'V', substr($d, 0x3c, 4);
    return undef unless $pe + 24 + 2 <= length($d) && substr($d, $pe, 4) eq "PE\0\0";
    my $opt = $pe + 24; my $magic = unpack 'v', substr($d, $opt, 2);
    my $dirs = $magic == 0x10b ? $opt + 96 : $magic == 0x20b ? $opt + 112 : return undef;
    my $secdir = $dirs + 4 * 8;
    return undef unless $secdir + 8 <= length $d;
    my ($cva, $csize) = unpack 'VV', substr($d, $secdir, 8);
    my @ex = sort { $a->[0] <=> $b->[0] } grep { $_->[1] > 0 } ([$opt + 64, 4], [$secdir, 8], [$cva, $csize]);
    my $s = ''; my $p = 0;
    for my $e (@ex) { next if $e->[0] < $p; $s .= substr($d, $p, $e->[0] - $p); $p = $e->[0] + $e->[1] }
    $s .= substr($d, $p) if $p < length $d;
    my $pad = ((length($d) + 7) & ~7) - length $d;
    $s .= "\0" x $pad if $pad > 0;
    sha1($s);
}

my (@entry, $newest);
$newest = 0;
my $link = tlv(0xa2, tlv(0x80, bmp('<<<Obsolete>>>')));
my %seen;
for my $f (@files) {
    -f $f or die "xpmakecat: no $f\n";
    my $mt = (stat $f)[9]; $newest = $mt if $mt > $newest;
    my $d = slurp($f);
    my ($hash, $data, $subject);
    if (defined($hash = pe_hash($d))) {
        # SpcPeImageData: { flags BIT STRING (5 unused bits, 0xA0), file [0] SpcLink }
        $data = seq(oid('1.3.6.1.4.1.311.2.1.15'), seq("\x03\x02\x05\xa0", tlv(0xa0, $link)));
        $subject = '{C689AAB8-8E78-11D0-8C47-00C04FC295EE}';
    } else {
        $hash = sha1($d);
        $data = seq(oid('1.3.6.1.4.1.311.2.1.25'), $link);
        $subject = '{DE351A42-8E59-11D0-8C47-00C04FC295EE}';
    }
    my $tag = uc unpack 'H*', $hash;
    next if $seen{$tag}++;                      # (two files with the same contents: one member)
    # SpcIndirectDataContent: { data { type, value }, messageDigest { algorithm, digest } }
    my $indirect = seq($data, seq(seq(oid('1.3.14.3.2.26'), null()), octets($hash)));
    # CatMemberInfo: { subject type, certificate version }
    my $member = seq(tlv(0x1e, bmp($subject)), integer(0x200));
    push @entry, [$tag, seq(octets(utf16le($tag) . "\0\0"),
                            set(attribute('1.3.6.1.4.1.311.2.1.4', $indirect),
                                attribute('1.3.6.1.4.1.311.12.2.2', $member)))];
}
# (the members by their tags, as mscat32 sorts them)
@entry = sort { $a->[0] cmp $b->[0] } @entry;

my @t = gmtime $newest;
my $utc = sprintf '%02d%02d%02d%02d%02d%02dZ', $t[5] % 100, $t[4] + 1, $t[3], $t[2], $t[1], $t[0];
my @ctl = (seq(oid('1.3.6.1.4.1.311.12.1.1')),
           octets(substr(pack("H*", $entry[0][0]), 0, 16)),
           tlv(0x17, $utc),
           seq(oid('1.3.6.1.4.1.311.12.1.2'), null()),
           seq(map { $_->[1] } @entry));
if (defined $osattr) {
    # CatNameValue: { tag BMPString, flags (CRYPTCAT_ATTR_NAMEASCII | DATAASCII | AUTHENTICATED: 0x10010001),
    # value: the Unicode string with its terminator }, as an extension of the trust list
    my $nv = seq(tlv(0x1e, bmp('OSAttr')), integer(0x10010001), octets(utf16le($osattr) . "\0\0"));
    push @ctl, tlv(0xa0, seq(seq(oid('1.3.6.1.4.1.311.12.2.1'), octets($nv))));
}
my $ctl = seq(@ctl);
my $sha1alg = seq(oid('1.3.14.3.2.26'), null());

my $signed;
if (defined $key) {
    my @der = map { slurp($_) } @certs;
    # (the issuer and serial number of the signer's certificate: tbsCertificate { [0] version, serial,
    # signature algorithm, issuer ... })
    my $c = $der[0];
    my (undef, $h0) = der_at($c, 0); my $p = $h0;      # Certificate
    my (undef, $h1) = der_at($c, $p); $p += $h1;        # tbsCertificate
    my ($tv, $hv, $lv) = der_at($c, $p); $p += $hv + $lv if $tv == 0xa0;
    my (undef, $hs, $ls) = der_at($c, $p); my $serial = substr($c, $p, $hs + $ls); $p += $hs + $ls;
    my (undef, $ha, $la) = der_at($c, $p); $p += $ha + $la;
    my (undef, $hi, $li) = der_at($c, $p); my $issuer = substr($c, $p, $hi + $li);
    # (the content octets of the trust list)
    my (undef, $hc) = der_at($ctl, 0);
    my @attr = sort { $a cmp $b } (attribute('1.2.840.113549.1.9.3', oid('1.3.6.1.4.1.311.10.1')),
                     attribute('1.2.840.113549.1.9.4', octets(sha1(substr($ctl, $hc)))));
    my $attrs = join '', @attr;
    my $dir = tempdir(CLEANUP => 1);
    open(my $a, '>:raw', "$dir/attrs") or die; print $a set($attrs); close $a;
    system('openssl', 'dgst', '-sha1', '-sign', $key, '-out', "$dir/sig", "$dir/attrs") == 0
        or die "xpmakecat: openssl could not sign with $key\n";
    my $sig = slurp("$dir/sig");
    my $signer = seq(integer(1), seq($issuer, $serial), $sha1alg, tlv(0xa0, $attrs),
                     seq(oid('1.2.840.113549.1.1.1'), null()), octets($sig));
    $signed = seq(integer(1), set($sha1alg), seq(oid('1.3.6.1.4.1.311.10.1'), tlv(0xa0, $ctl)),
                  tlv(0xa0, join '', @der), set($signer));
} else {
    $signed = seq(integer(1), set(), seq(oid('1.3.6.1.4.1.311.10.1'), tlv(0xa0, $ctl)), set());
}
my $cat = seq(oid('1.2.840.113549.1.7.2'), tlv(0xa0, $signed));

open(my $o, '>:raw', $out) or die "xpmakecat: $out: $!\n";
print $o $cat; close $o;
