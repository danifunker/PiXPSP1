#!/usr/bin/perl
# The components to link again for the order of their C++ constructors (build/build-xp.sh srcorder).
#
# The linker of XP gets the objects of a component in the order of its SOURCES, and that is the order in which
# the global objects of the image are constructed. Until 2026-11-26 build/make-xplib.sh gave them in the order
# of their names: cimwin32.dll, whose first source constructs what the others use, faulted as it was loaded.
# An image can depend on the order only where C++ initializers come from more than one of its own objects:
# its map names them ("...$initializer$... objs:name.obj").
#
#   xpsrcorder.pl IMAGEDIR OWNERDIR BUILD-STATUS.txt MARKDIR
#
# Prints the component of each such image that has no mark in MARKDIR (make-xplib.sh leaves one for each
# component it builds, now that it keeps the order). The component of an image: OWNERDIR/<image> (written by
# make-xplib.sh), else the line of BUILD-STATUS.txt for it. Images of Wine modules and images no component
# is known for (the MFC and C++ run-time DLLs, made by scripts of their own; an image that never linked whole)
# are named on stderr.
use strict; use warnings;
my ($img, $own, $status, $mark) = @ARGV;
die "usage: xpsrcorder.pl IMAGEDIR OWNERDIR BUILD-STATUS.txt MARKDIR\n" unless defined $mark;
my %owner;
if (opendir(my $d, $own)) { for my $f (readdir $d) { next if $f =~ /^\./; open(my $h, "<", "$own/$f") or next; my $c = <$h>; next unless defined $c; chomp $c; (my $stem = lc $f) =~ s/\.[^.]*$//; $owner{$stem} //= $c } }
if (open(my $s, "<", $status)) { while (<$s>) { next if /^#/; my (undef, $i, $c) = split ' '; next unless defined $c && $i =~ /^(.+)\.(exe|dll|sys|cpl|ocx|drv|ax|scr|acm|tsp|ime|com)$/i; $owner{lc $1} //= $c } }
my (%want, @other);
opendir(my $d, $img) or die "xpsrcorder: $img: $!\n";
for my $m (sort grep { /\.map$/i } readdir $d) {
    open(my $h, "<", "$img/$m") or next; my %objs;
    while (<$h>) { $objs{$1} = 1 if /\$initializer\$\S*\s+[0-9a-f]{8}(?:[0-9a-f]{8})?\s+(?:f\s+)?(?:i\s+)?objs:(\S+)/i }
    next unless keys %objs >= 2;
    (my $stem = lc $m) =~ s/\.map$//;
    my $c = $owner{$stem};
    if (!defined $c || $c =~ /^wine:/) { push @other, $stem . (defined $c ? " ($c)" : ""); next }
    (my $k = lc $c) =~ tr{/}{_};
    $want{$c} = 1 unless -e "$mark/$k";
}
print "$_\n" for sort keys %want;
print STDERR "   no component of the list is known for (a script of its own builds it, or it was never linked whole): @other\n" if @other;
