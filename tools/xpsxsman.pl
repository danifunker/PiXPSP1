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
#  - the hashes of the files, which the tools of the build lab put in after the build (they are not
#    in the tree): each <file name="X"> of the manifest whose file is in ASSEMBLY-DIR gets
#    hash="<its SHA-1>" hashalg="SHA1", as the manifests of the XP CD have them.
use strict; use warnings;
# (the SHA-1 by sha1sum: the Perl of the build image has no Digest::SHA)
sub sha1hex { open(my $p, "-|", "sha1sum", "-b", $_[0]) or die "xpsxsman: sha1sum: $!\n"; my $l = <$p>; close $p; $l =~ /^([0-9a-f]{40})/ or die "xpsxsman: no hash of $_[0]\n"; $1 }
my ($src, $out, $dir) = @ARGV;
die "usage: xpsxsman.pl SOURCE OUT [ASSEMBLY-DIR] < DEFINES\n" unless defined $out;
my $d = do { local $/; <STDIN> } // '';
my @def;
while ($d =~ /-D(\w+)=(L?)"\\"([^"\\]*)\\""/g) { push @def, [$1, "$2\"$3\""] }
open(my $h, '<:raw', $src) or die "xpsxsman: $src: $!\n";
my $t = do { local $/; <$h> }; close $h;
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
