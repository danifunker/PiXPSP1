#!/usr/bin/perl
# xpdef64.pl MAP DEF: an export list that names C++ functions and data by the decorated names of a 32-bit
# compiler (the lists the tree keeps for x86, the port's for ARM), for a 64-bit build: each such name that
# the image does not define is replaced by the name the image has for the same thing, taken from the map of
# its last link (as tools/xpdefdeco.pl takes the decorated names of undecorated exports). A 64-bit name is
# the 32-bit one with an E (__ptr64) after every pointer, reference and member function qualifier, so the
# two are compared with those letters left out. Where a type itself differs between the two (a size_t, an
# INT_PTR) the names do not match this way and the entry stays as it is; those are listed on stderr.
# The first build of such a DLL has no map yet, and a function nothing else refers to is not in a map at all
# when its export did not resolve (the linker drops it: ShowDcNotFoundErrorDialog of netid.dll): so the
# external names the objects of the component define are read as well, OBJ... (COFF, plain or /bigobj).
use strict;
my ($map, $def, @objs) = @ARGV;
my (%pub, %key);
sub key { my $s = shift; $s =~ s/(?<=[PQRSA])E(?=[A-D])//g; $s =~ s/(\@\@[A-Z])E(?=[A-D])/$1/; $s }
sub add { my $s = shift; return if $pub{$s}; $pub{$s} = 1; push @{ $key{ key($s) } }, $s }
if (open(my $m, '<', $map)) {
    while (<$m>) {
        next unless /^ [0-9a-f]{4}:[0-9a-f]{8}\s+(\?\S+)\s+[0-9a-f]{16}\s/;
        add($1);
    }
    close $m;
}
for my $o (@objs) {
    open(my $h, '<:raw', $o) or next; local $/; my $b = <$h>; close $h;
    next if length $b < 60;
    my ($big, $nsec, $symp, $nsym) = (0);
    if (unpack('v', $b) == 0 && unpack('v', substr($b, 2, 2)) == 0xffff && unpack('v', substr($b, 4, 2)) >= 2) {
        $big = 1; ($symp, $nsym) = unpack('VV', substr($b, 48, 8));
    } else { ($symp, $nsym) = unpack('VV', substr($b, 8, 8)) }
    my $sz = $big ? 20 : 18; my $str = $symp + $nsym * $sz;
    next if !$symp || $str > length $b;
    for (my $i = 0; $i < $nsym; $i++) {
        my $e = substr($b, $symp + $i * $sz, $sz);
        my ($sec, $class, $aux) = $big ? unpack('x12 l x2 C C', $e) : unpack('x12 s x2 C C', $e);
        if ($class == 2 && $sec > 0) {
            my $n; my ($z, $off) = unpack('VV', $e);
            if ($z == 0) { $n = unpack('Z*', substr($b, $str + $off, 4096)) } else { $n = unpack('Z8', $e) }
            add($n) if $n =~ /^\?/;
        }
        $i += $aux;
    }
}
exit 0 unless %pub;
open(my $d, '<', $def) or die "$def: $!\n"; my @l = <$d>; close $d;
my ($in, $n, @no) = (0, 0);
for (@l) {
    $in = 1, next if /^\s*EXPORTS\b/i;
    next unless $in && /^(\s*(?:[A-Za-z_]\w*\s*=\s*)?)(\?[^\s=]+)(.*)$/s;     # (a name alone, or the alias of an export: Name=?decorated)
    my ($lead, $name, $rest) = ($1, $2, $3);
    next if $pub{$name};
    my $c = $key{ key($name) };
    if ($c && @$c == 1) { $_ = "$lead$c->[0]$rest"; $n++ } else { push @no, $name }
}
if ($n) { open($d, '>', $def) or die "$def: $!\n"; print $d @l; close $d }
print STDERR "xpdef64: $n names of the export list changed to those of the image" . (@no ? ", " . scalar(@no) . " without a counterpart (" . join(" ", @no[0 .. ($#no < 3 ? $#no : 3)]) . ")" : "") . "\n" if $n || @no;
