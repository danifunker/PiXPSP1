#!/usr/bin/perl
# xpsxsman.pl: the manifest of a side by side assembly as XP's build makes it of its source.
#
#   xpsxsman.pl SOURCE.manifest OUT.man [ASSEMBLY-DIR] < DEFINES
#
# Two steps of XP's build:
#  - the manifest preprocessor (base\win32\fusion\tools\preprocessor, MANIFEST_PREPROCESSOR_NAME of
#    makefile.def): each name of SXS_MANIFEST_DEFINES (-DSXS_ASSEMBLY_NAME="\"...\"" ..., read here
#    from the standard input as makefile.def has them) replaced by its value wherever it stands,
#    in the order of the definitions; the value is the string with its quotes, as the command line
#    leaves it (name=SXS_ASSEMBLY_NAME becomes name="Microsoft.Windows.Common-Controls");
#  - the hashes of the files, which the tools of the build lab put in after the build: each
#    <file name="X"> of the manifest whose file is in ASSEMBLY-DIR gets hash="..." hashalg="SHA1",
#    the SHA-1 the installer checks it by (below: of an image not its bytes but its digest stream).
use strict; use warnings;
# The hash of a file as the side by side installer computes it (sxs\hashfile.cpp, HASHFLAG_AUTODETECT):
# of a PE image the digest stream of imagehlp (ImageGetDigestStream of sdktools\debuggers\imagehlp\dice.cxx,
# at the level CERT_PE_IMAGE_DIGEST_ALL_IMPORT_INFO: resources and debug information left out), of
# any other file its bytes. The stream of an image, as that routine emits it:
#   - the file up to its NT headers;
#   - the NT headers (248 bytes of a 32-bit image, 264 of a 64-bit one: IMAGE_NT_HEADERS64) with the checksum, the security directory,
#     the resource directory, SizeOfImage and SizeOfInitializedData zero, and the address of the
#     relocation directory zero when the resources come before it;
#   - the section headers, those of the resource section and of a section named .debug with their
#     sizes and addresses zero (the relocation section's addresses too, in the case above);
#   - the raw data of each section, without the resource directory and without a .debug section.
# Returns the bytes to hash, or undef for a file that is no such image.
sub image_digest_stream {
    my $d = shift;
    return undef unless length($d) >= 0x40 && substr($d, 0, 2) eq 'MZ';
    my $nt = unpack 'V', substr($d, 0x3c, 4);
    return undef unless $nt + 264 <= length($d) && substr($d, $nt, 4) eq "PE\0\0";
    my ($nsec, $optsize) = (unpack('v', substr($d, $nt + 6, 2)), unpack('v', substr($d, $nt + 20, 2)));
    my $opt = $nt + 24;
    # (PE32, or PE32+ of a 64-bit image, as dice.cxx takes both: the data directories are 16 bytes further on
    # in the longer optional header, the other members used here are at the same places)
    my $magic = unpack('v', substr($d, $opt, 2));
    return undef unless $magic == 0x10b || $magic == 0x20b;
    my ($dd, $hlen) = $magic == 0x20b ? (112, 264) : (96, 248);
    my $dir = $opt + $dd;
    my ($resva, $ressize) = unpack 'VV', substr($d, $dir + 8 * 2, 8);
    my ($relva, $relsize) = unpack 'VV', substr($d, $dir + 8 * 5, 8);
    my $hdr = substr($d, $nt, $hlen);
    my $o = 24;     # (the optional header within the copy)
    substr($hdr, $o + 64, 4) = "\0" x 4;                # CheckSum
    substr($hdr, $o + $dd + 8 * 4, 8) = "\0" x 8;        # the security directory
    my $sh = $opt + $optsize;
    my @sec = map { [unpack 'a8VVVV', substr($d, $sh + 40 * $_, 24)] } 0 .. $nsec - 1;   # name, vsize, va, rawsize, rawptr
    my @copy = map { substr($d, $sh + 40 * $_, 40) } 0 .. $nsec - 1;
    my ($relhdr, $debugoff, $debugadded, @ex) = (-1, 0xffffffff, 1);
    my $zero = sub { substr($copy[$_[0]], 8, 16) = "\0" x 16 };
    for my $i (0 .. $nsec - 1) {
        my ($name, $vsize, $va, $rawsize, $rawptr) = @{$sec[$i]};
        $relhdr = $i if $relsize && $va <= $relva && $va + $vsize >= $relva + $relsize;
        $zero->($i) if $ressize && $va <= $resva && $va + $vsize >= $resva + $ressize;
        if (substr($name, 0, 7) eq ".debug\0") {
            ($debugoff) = unpack 'V', substr($copy[$i], 12, 4);
            push @ex, [$rawptr, unpack('V', substr($copy[$i], 16, 4))];
            $zero->($i); $debugadded = 0;
        }
    }
    my $relzero = sub {
        substr($hdr, $o + $dd + 8 * 5, 4) = "\0" x 4;
        substr($copy[$relhdr], 20, 4) = "\0" x 4; substr($copy[$relhdr], 12, 4) = "\0" x 4;
    };
    # (the resources are not in the digest)
    $relzero->() if $resva < $relva && $relhdr != -1;
    substr($hdr, $o + $dd + 8 * 2, 8) = "\0" x 8;
    substr($hdr, $o + 56, 4) = "\0" x 4; substr($hdr, $o + 8, 4) = "\0" x 4;      # SizeOfImage, SizeOfInitializedData
    {   # (the resource directory by its place in the file: ImageRvaToVa)
        my ($s) = grep { $resva >= $_->[2] && $resva < $_->[2] + ($_->[1] > $_->[3] ? $_->[1] : $_->[3]) } @sec;
        push @ex, [$resva - $s->[2] + $s->[4], $ressize] if $s && $ressize;
    }
    $relzero->() if !$debugadded && $debugoff < $relva && $relhdr != -1;
    @ex = sort { $a->[0] <=> $b->[0] } @ex;
    # (a range of the file without the excluded ranges, as EXCLUDE_LIST::Emit walks them)
    my $emit = sub {
        my ($off, $size) = @_; my $out = '';
        for my $e (@ex) {
            last unless $size > 0;
            if ($e->[0] >= $off) {
                my $n = $e->[0] - $off; $n = $size if $n > $size;
                if ($n) { $out .= substr($d, $off, $n); $size -= $n; $off += $n }
            }
            if ($size && $e->[0] + $e->[1] >= $off) {
                my $n = $e->[0] + $e->[1] - $off; $n = $size if $n > $size;
                $size -= $n; $off += $n;
            }
        }
        $out .= substr($d, $off, $size) if $size;
        $out;
    };
    my $stream = ($nt ? $emit->(0, $nt) : '') . $hdr . join('', @copy);
    $stream .= $emit->($_->[4], $_->[3]) for @sec;
    $stream;
}

# (the SHA-1 by sha1sum: the Perl of the build image has no Digest::SHA)
sub sha1hex {
    my $f = shift;
    open(my $h, "<:raw", $f) or die "xpsxsman: $f: $!\n"; my $d = do { local $/; <$h> }; close $h;
    my $s = image_digest_stream($d) // $d;
    my $t = "$f.hash.tmp"; open(my $o, ">:raw", $t) or die "xpsxsman: $t: $!\n"; print $o $s; close $o;
    open(my $p, "-|", "sha1sum", "-b", $t) or die "xpsxsman: sha1sum: $!\n"; my $l = <$p>; close $p; unlink $t;
    $l =~ /^([0-9a-f]{40})/ or die "xpsxsman: no hash of $f\n"; $1
}
my ($src, $out, $dir) = @ARGV;
die "usage: xpsxsman.pl SOURCE OUT [ASSEMBLY-DIR] < DEFINES\n" unless defined $out;
my $d = do { local $/; <STDIN> } // '';
my @def;
while ($d =~ /-D(\w+)=(L?)"\\"([^"\\]*)\\""/g) { push @def, [$1, "$2\"$3\""] }
open(my $h, '<:raw', $src) or die "xpsxsman: $src: $!\n";
my $t = do { local $/; <$h> }; close $h;
# (first its comments out, as the preprocessor strips them, StripComments of manifestprocessor.cpp: a
# comment /* */ wholly, // to the end of its line with the line ends after it, which become one; the
# comment that heads syssetup.manifest, and pixpsetup's, made a manifest the parser refused)
$t =~ s{/\*.*?\*/|//[^\r\n]*[\r\n]*}{ substr($&, 0, 2) eq '//' ? "\n" : '' }gse;
# (and nothing before its first line: the manifest of syssetup.dll on the CD begins with <?xml)
$t =~ s/\A\s+//;
for my $p (@def) { my ($n, $v) = @$p; $t =~ s/\Q$n\E/$v/g }
if (defined $dir) {
    $t =~ s{(<file\s+name\s*=\s*"([^"]+)")(?![^>]*\bhash\s*=)}{
        my ($head, $name) = ($1, $2);
        my ($f) = grep { lc $_ eq lc $name } do { opendir(my $dh, $dir) or die "xpsxsman: $dir: $!\n"; readdir $dh };
        defined $f ? "$head hash=\"" . sha1hex("$dir/$f") . "\" hashalg=\"SHA1\"" : $head
    }ge;
}
open(my $o, '>:raw', $out) or die "xpsxsman: $out: $!\n";
print $o $t; close $o;
