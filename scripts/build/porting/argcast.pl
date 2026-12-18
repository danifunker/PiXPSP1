#!/usr/bin/perl
# argcast.pl LOG SRCDIR TYPE-REGEX: for each error C2664 "cannot convert argument N from 'X' to 'Y'" of the log whose
# Y matches, the Nth argument of the call that starts on that line is cast to Y. For a parameter a newer header
# has widened where the caller's variable is of a type a shared header fixes.
use strict;
my ($log, $dir, $want) = @ARGV; open my $h, "<", $log or die; my (%e, %seen);
while (<$h>) { while (/([\w.]+)\((\d+)\): error C2664: '\w+ (\w+)\(.*?': cannot convert argument (\d+) from '([^']+)' to '([^']+)'/g) { my ($ef, $el, $efn, $ea, $et) = ($1, $2, $3, $4, $6); next unless $et =~ /$want/; next if $seen{"$ef:$el:$ea"}++; push @{ $e{lc $ef} }, [$el, $efn, $ea, $et] } }
for my $f (sort keys %e) {
    my $p = "$dir/$f"; open my $s, "<", $p or next; binmode $s; local $/; my $t = <$s>; close $s; my $ch = 0;
    for my $x (sort { $b->[0] <=> $a->[0] } @{ $e{$f} }) {          # from the end: offsets stay valid
        my ($ln, $fn, $argno, $to) = @$x; $to =~ s/ \*/*/g;
        my $pos = 0; for (2 .. $ln) { $pos = index($t, "\n", $pos) + 1 }
        my $c = index($t, "$fn(", $pos); if ($c < 0 || $c - $pos > 400) { print "SKIP $f:$ln: no call of $fn\n"; next }
        my $i = $c + length($fn) + 1; my ($d, $n, $start) = (1, 1, $i);
        for (; $i < length $t; $i++) { my $ch1 = substr($t, $i, 1);
            if ($ch1 eq "(") { $d++ } elsif ($ch1 eq ")") { $d--; if ($d == 0) { last } }
            elsif ($ch1 eq "," && $d == 1) { last if $n == $argno; $n++; $start = $i + 1 } }
        if ($n != $argno) { print "SKIP $f:$ln: argument $argno not found\n"; next }
        my $arg = substr($t, $start, $i - $start); my ($lead) = $arg =~ /^(\s*)/; my $body = substr($arg, length $lead);
        next if $body =~ /^\(\Q$to\E\)/;
        substr($t, $start, $i - $start) = "$lead($to)$body"; $ch++;
    }
    if ($ch) { open $s, ">", $p or die; binmode $s; print $s $t; close $s; print "$f: $ch\n" }
}
