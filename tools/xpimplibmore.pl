#!/usr/bin/perl
# xpimplibmore.pl DEFLIB LINKLIB: does the import library the linker made of a DLL (LINKLIB) import
# names that the one made of its .def (DEFLIB) has not? Those are the exports the sources mark
# themselves, __declspec(dllexport): the members of CLexer of adsldpc.dll, which adsldp.dll links, and
# which ldapc.def does not name. Prints the names and ends with 0 if there are any, with 1 if none.
# (make-xplib.sh told the two libraries apart by their size, which says nothing once the first has
# had objects added to it.)
use strict;
sub imports {
    my ($f) = @_; my %s;
    open my $h, "<:raw", $f or return \%s;
    my ($mg, $hd, $d);
    read($h, $mg, 8) == 8 && $mg eq "!<arch>\n" or return \%s;
    read($h, $hd, 60) == 60 && substr($hd, 0, 16) =~ m{^/ } or return \%s;
    my $sz = substr($hd, 48, 10) + 0;
    read($h, $d, $sz) == $sz or return \%s;
    my $n = unpack("N", $d);
    for (split /\0/, substr($d, 4 + 4 * $n)) { $s{$_} = 1 if /^__imp_/ }
    return \%s;
}
my ($def, $link) = map { imports($_) } @ARGV[0, 1];
my @more = grep { !$def->{$_} } sort keys %$link;
print "$_\n" for @more;
exit(@more ? 0 : 1);
