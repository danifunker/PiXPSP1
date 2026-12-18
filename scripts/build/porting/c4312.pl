#!/usr/bin/perl
# c4312.pl LOG SRCDIR [apply [FILE:LINE...]]: the C4312 errors of a build log (a 32-bit value cast to a pointer)
# with their source lines; "apply" puts the pointer-sized integer of the same signedness between the value and
# the cast ((HMENU)nID -> (HMENU)(UINT_PTR)nID), for every error or for those named. Right where the value is
# a number kept in a pointer; where it is a pointer that was cut short earlier the variable must be widened.
use strict;
my ($log, $dir, $apply, @only) = @ARGV; my %only = map { lc $_ => 1 } @only;
my %mid = (int => "INT_PTR", long => "LONG_PTR", LONG => "LONG_PTR", UINT => "UINT_PTR", DWORD => "DWORD_PTR", ULONG => "ULONG_PTR",
           "unsigned int" => "UINT_PTR", "unsigned long" => "ULONG_PTR", WORD => "UINT_PTR", BOOL => "INT_PTR", LCID => "DWORD_PTR");
open my $h, "<", $log or die; my (%e, %seen);
while (<$h>) { while (/([\w.]+)\((\d+)\): error C4312: 'type cast': conversion from '([^']+)' to '([^']+)'/g) { next if $seen{"$1:$2:$3:$4"}++; push @{ $e{lc $1} }, [$2, $3, $4] } }
for my $f (sort keys %e) {
    my ($p) = grep { -f } "$dir/$f"; unless ($p) { opendir my $d, $dir; ($p) = map { "$dir/$_" } grep { lc $_ eq $f } readdir $d } next unless $p;
    open my $s, "<", $p or next; binmode $s; my @l = <$s>; close $s; my $ch = 0;
    for my $x (sort { $a->[0] <=> $b->[0] } @{ $e{$f} }) {
        my ($ln, $from, $to) = @$x; my $line = $l[$ln - 1]; (my $show = $line) =~ s/^\s+|\s+$//g;
        if (!$apply) { print "$f:$ln: [$from -> $to] $show\n"; next }
        next if %only && !$only{"$f:$ln"};
        my $m = $mid{$from} or do { print "SKIP $f:$ln: no integer for $from\n"; next };
        (my $re = quotemeta $to) =~ s/\\ /\\s*/g; $re =~ s/(\\\*)/\\s*$1/g;
        my $n = () = $line =~ /\(\s*$re\s*\)(?!\s*\(\s*$m\s*\))/g;
        if ($n != 1) { print "SKIP $f:$ln: $n casts to $to: $show\n"; next }
        $line =~ s/(\(\s*$re\s*\))(?!\s*\(\s*$m\s*\))/$1($m)/; $l[$ln - 1] = $line; $ch++;
    }
    if ($ch) { open $s, ">", $p or die "$p: $!"; binmode $s; print $s @l; close $s; print "$f: $ch\n" }
}
