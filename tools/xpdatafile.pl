#!/usr/bin/perl
# xpdatafile.pl FILE...: exit 0 when every FILE is data, 1 when one is code (the code of the machine
# of a tree or a CD, x86, which the port never carries): an image (MZ), or a cabinet whose file table
# names one (by the extensions of code, those of tools/xpsetupfiles.pl, in their compressed forms too).
# A cabinet in a cabinet is looked into in turn, by 7z when there is one (pchdt_w3.cab of the CD, with
# pss.cab and rcBuddy.cab); without 7z it counts as code, as what cannot be seen into. The names of a
# cabinet's files are in its header (CFFILE), uncompressed, whatever the compression of their data.
# For tools/xpsetupfiles.pl (the CD's cabinets of help content, which pchealth.inf copies) and
# build/make-xplib.sh (the MISCFILES of a component, pchealth\Binary_release: hscxpsp1.cab).
#   perl xpdatafile.pl FILE...             (-v: say why a file is code)
#   require "xpdatafile.pl"; XPDataFile::is_data(FILE)
package XPDataFile;
use strict; use warnings;
use File::Temp qw(tempfile);

our $CODE = qr/\.(exe|dll|sys|drv|cpl|ocx|scr|com|acm|ax|tsp|ime|efi|mod|vxd|386|tlb|olb|rll|ds|tsk|rom|ppd_?|ex_|dl_|sy_|dr_|cp_|oc_|sc_|ac_|ts_|im_|ef_|mo_|vx_|tl_|ol_|rl_)$/i;
our $WHY = "";

# the names of the files of a cabinet (CFHEADER: coffFiles at 16, cFiles at 28; each CFFILE 16 bytes
# and its name, NUL-terminated)
sub cab_names {
    my ($d) = @_;
    return () unless length($d) >= 36 && substr($d, 0, 4) eq "MSCF";
    my ($off, $nfi) = unpack "x16 V x8 v", $d;
    my @n;
    for (1 .. $nfi) {
        last if $off + 16 >= length $d;
        my ($n) = unpack "Z*", substr($d, $off + 16);
        push @n, $n; $off += 16 + length($n) + 1;
    }
    return @n;
}
# one file of a cabinet, by 7z (undef without it)
sub member {
    my ($cab, $name) = @_;
    open(my $p, "-|", "7z", "e", "-so", "--", $cab, $name) or return undef;
    binmode $p; local $/; my $d = <$p>; close $p;
    return ($? == 0 && defined $d && length $d) ? $d : undef;
}
sub is_data_bytes {
    my ($d, $path, $depth) = @_;
    if (substr($d, 0, 2) eq "MZ") { $WHY = "an image"; return 0 }
    return 1 unless substr($d, 0, 4) eq "MSCF";
    my @n = cab_names($d);
    for my $n (@n) {
        if ($n =~ $CODE) { $WHY = "holds $n"; return 0 }
        next unless $n =~ /\.(cab|ca_)$/i;
        if ($depth >= 4) { $WHY = "cabinets too deep: $n"; return 0 }
        if (!defined $path) { my $fh; ($fh, $path) = tempfile(UNLINK => 1, SUFFIX => ".cab"); binmode $fh; print $fh $d; close $fh }
        my $in = member($path, $n);
        unless (defined $in) { $WHY = "holds $n, not looked into (no 7z)"; return 0 }
        return 0 unless is_data_bytes($in, undef, $depth + 1);
    }
    return 1;
}
sub is_data {
    my ($path) = @_;
    $WHY = "";
    open(my $f, "<:raw", $path) or do { $WHY = "cannot read"; return 0 };
    local $/; my $d = <$f>; close $f;
    return is_data_bytes($d, $path, 0);
}

unless (caller) {
    my $v = @ARGV && $ARGV[0] eq "-v" ? shift : 0;
    die "usage: xpdatafile.pl [-v] FILE...\n" unless @ARGV;
    for (@ARGV) { unless (is_data($_)) { print STDERR "$_: code ($WHY)\n" if $v; exit 1 } }
    exit 0;
}
1;
