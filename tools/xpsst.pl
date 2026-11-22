#!/usr/bin/perl
# xpsst.pl: a serialized certificate store (.sst) of PEM certificates, as crypt32 writes one with
# CertSaveStore(CERT_STORE_SAVE_AS_STORE) and as initpki takes the root stores of its resources
# (IDR_ROOTS, IDR_AUTHROOTS: certs\roots.sst, certs\authroots.sst, which setup adds to the local
# machine's Root and AuthRoot stores, initpki.cpp AddLocalMachineRootCertificates).
#
# The format (certstor\newstor.cpp, FILE_HDR and FILE_ELEMENT_HDR): the header {DWORD 0, DWORD 'CERT'},
# then of each certificate its properties and then the certificate, each an element
# {DWORD type, DWORD encoding (1, X509_ASN_ENCODING), DWORD length, the data}, and an element of type 0
# at the end. The properties written: the SHA-1 hash (CERT_SHA1_HASH_PROP_ID 3, as XP's own stores
# have it), the friendly name (CERT_FRIENDLY_NAME_PROP_ID 11, the label of the certificate in the
# bundle: "GlobalSign Root CA" of curl's cacert.pem, of Mozilla's certdata.txt) and, with -eku, the
# purposes the root is trusted for (CERT_ENHKEY_USAGE_PROP_ID 9).
#
# Usage:  perl tools/xpsst.pl [-rsa] [-eku OID[,OID...]] [-report FILE] OUT.sst BUNDLE.pem...
#   -rsa      only certificates of an RSA key (rsaEncryption): XP's crypto providers have no elliptic
#             curves, so a root of an EC key cannot verify a chain on XP; each one left out is reported
#   -eku      the purposes, as OIDs (1.3.6.1.5.5.7.3.1: server authentication, what the roots of
#             curl's cacert.pem are trusted for by Mozilla)
#   -report   writes a line per certificate: kept or left out, key, signature, expiry, name
use strict; use warnings;
# (the SHA-1 by Digest::SHA, or by sha1sum where Perl has no Digest::SHA, and Base64 decoded here: the Perl
# of the build image is perl-base, which has neither Digest::SHA nor MIME::Base64)
my $have_sha = eval { require Digest::SHA; 1 };
my $tmp;
sub sha1 {
    return Digest::SHA::sha1($_[0]) if $have_sha;
    open(my $fh, ">:raw", $tmp) or die "xpsst: $tmp: $!\n"; print $fh $_[0]; close $fh;
    open(my $p, "-|", "sha1sum", "-b", $tmp) or die "xpsst: sha1sum: $!\n"; my $l = <$p>; close $p;
    $l =~ /^([0-9a-f]{40})/ or die "xpsst: no hash\n"; pack "H*", $1;
}
sub decode_base64 { my $s = shift; $s =~ tr{A-Za-z0-9+/}{}cd; $s =~ tr{A-Za-z0-9+/}{ -_};
    my $r = ""; while ($s =~ /(.{1,60})/gs) { $r .= unpack "u", chr(32 + length($1) * 3 / 4) . $1 } return $r }

my ($rsa, $eku, $report) = (0, undef, undef);
while (@ARGV && $ARGV[0] =~ /^-/) {
    my $o = shift;
    if ($o eq "-rsa") { $rsa = 1 }
    elsif ($o eq "-eku") { $eku = shift }
    elsif ($o eq "-report") { $report = shift }
    else { die "xpsst: unknown option $o\n" }
}
@ARGV >= 2 or die "usage: xpsst.pl [-rsa] [-eku OID,...] [-report FILE] OUT.sst BUNDLE.pem...\n";
my $out = shift;
$tmp = "$out.sha1";

# DER: the tag, the length and the offset of the contents of the element at $p
sub der { my ($d, $p) = @_; my $t = ord substr $d, $p, 1; my $l = ord substr $d, $p + 1, 1; my $h = 2;
    if ($l & 0x80) { my $n = $l & 0x7f; $l = 0; $l = $l * 256 + ord substr $d, $p + 2 + $_, 1 for 0 .. $n - 1; $h += $n }
    return ($t, $l, $p + $h) }
sub oid { my ($b) = @_; my @v = unpack "C*", $b; my @o = (int($v[0] / 40), $v[0] % 40); my $x = 0;
    for (@v[1 .. $#v]) { $x = $x * 128 + ($_ & 0x7f); unless ($_ & 0x80) { push @o, $x; $x = 0 } }
    return join ".", @o }
sub oidder { my @o = split /\./, shift; my $b = chr($o[0] * 40 + $o[1]);
    for my $x (@o[2 .. $#o]) { my @s = ($x & 0x7f); $x >>= 7; while ($x) { unshift @s, 0x80 | ($x & 0x7f); $x >>= 7 } $b .= pack "C*", @s }
    return "\x06" . chr(length $b) . $b }
# the key's algorithm, the signature's and the end of validity of a certificate
sub fields { my ($d) = @_;
    my (undef, undef, $c) = der($d, 0);                 # Certificate
    my ($t, $l, $p) = der($d, $c);                       # tbsCertificate
    my $e; ($t, $l, $e) = der($d, $p);
    if ($t == 0xa0) { $p = $e + $l; ($t, $l, $e) = der($d, $p) }   # [0] version
    $p = $e + $l;                                        # serial
    ($t, $l, $e) = der($d, $p); my $sigp = $e; $p = $e + $l;      # signature
    ($t, $l, $e) = der($d, $p); $p = $e + $l;            # issuer
    ($t, $l, $e) = der($d, $p); my $val = $e; $p = $e + $l;       # validity
    ($t, $l, $e) = der($d, $p); $p = $e + $l;            # subject
    ($t, $l, $e) = der($d, $p);                          # subjectPublicKeyInfo
    my ($t2, $l2, $e2) = der($d, $e); my ($t3, $l3, $e3) = der($d, $e2);
    my $key = oid(substr $d, $e3, $l3);
    ($t3, $l3, $e3) = der($d, $sigp); my $sig = oid(substr $d, $e3, $l3);
    ($t3, $l3, $e3) = der($d, $val); my $nb = $e3 + $l3; ($t3, $l3, $e3) = der($d, $nb);
    my $na = substr $d, $e3, $l3; $na = ($t3 == 0x17 ? (substr($na, 0, 2) < 50 ? "20" : "19") : "") . $na;
    return ($key, $sig, substr($na, 0, 8)) }

my %name = ("1.2.840.113549.1.1.1" => "RSA", "1.2.840.10045.2.1" => "EC",
    "1.2.840.113549.1.1.5" => "sha1RSA", "1.2.840.113549.1.1.11" => "sha256RSA",
    "1.2.840.113549.1.1.12" => "sha384RSA", "1.2.840.113549.1.1.13" => "sha512RSA",
    "1.2.840.10045.4.3.2" => "sha256ECDSA", "1.2.840.10045.4.3.3" => "sha384ECDSA",
    "1.2.840.10045.4.3.4" => "sha512ECDSA");
my $ekuprop = $eku ? do { my $s = join "", map { oidder($_) } split /,/, $eku; "\x30" . chr(length $s) . $s } : undef;
my $elem = sub { pack("VVV", $_[0], 1, length $_[1]) . $_[1] };

my ($sst, $n, $left, @rep) = (pack("VV", 0, 0x54524543), 0, 0);
my %seen;
for my $f (@ARGV) {
    open my $h, "<", $f or die "xpsst: $f: $!\n"; my @l = <$h>; close $h;
    my ($label, $b64, $in) = ("", "", 0);
    for my $i (0 .. $#l) {
        my $s = $l[$i]; $s =~ s/\r?\n$//;
        if ($s =~ /^-----BEGIN CERTIFICATE-----/) {
            $in = 1; $b64 = "";
            # (the label: the line above the line of ='s above the certificate, curl's bundle; else none)
            $label = "";
            for (my $j = $i - 1; $j >= 1; $j--) { next if $l[$j] =~ /^#/; if ($l[$j] =~ /^=+\s*$/) { ($label = $l[$j - 1]) =~ s/\s+$// } last }
            next }
        if ($s =~ /^-----END CERTIFICATE-----/) {
            $in = 0; my $d = decode_base64($b64);
            my ($key, $sig, $exp) = fields($d);
            my $k = $name{$key} // $key; my $g = $name{$sig} // $sig;
            if ($seen{sha1 $d}++) { next }
            if ($rsa && $key ne "1.2.840.113549.1.1.1") { $left++; push @rep, "left out ($k key)  $g  $exp  $label"; next }
            my $props = $elem->(3, sha1 $d);
            if ($label ne "") { my $u = $label; utf8::decode($u); $props .= $elem->(11, join("", map { pack "v", ord } split //, $u) . "\0\0") }
            $props .= $elem->(9, $ekuprop) if $ekuprop;
            $sst .= $props . $elem->(32, $d); $n++;
            push @rep, "kept     ($k key)  $g  $exp  $label";
            next }
        $b64 .= $s if $in;
    }
}
$sst .= pack "VVV", 0, 0, 0;
open my $o, ">:raw", $out or die "xpsst: $out: $!\n"; print $o $sst; close $o;
unlink $tmp;
if ($report) { open my $r, ">", $report or die "xpsst: $report: $!\n"; print $r "$_\n" for @rep; close $r }
print "xpsst: $out: $n certificates" . ($left ? ", $left left out (not RSA)" : "") . "\n";
