#!/usr/bin/perl
# ed.pl FILE < SPEC: literal replacements in FILE (line ends kept). SPEC: blocks "@@[g]\nOLD\n==\nNEW\n";
# "@@g" replaces every occurrence, "@@" exactly one (an error if OLD is absent or, without g, not unique).
my $f = shift; local $/; open my $h, '<:raw', $f or die "$f: $!"; my $t = <$h>; close $h;
my $crlf = ($t =~ /\r\n/); $t =~ s/\r\n/\n/g;
my $spec = <STDIN>; $spec =~ s/\r\n/\n/g; my $bad = 0;
for my $b (split /^@@/m, $spec) { next if $b !~ /\S/;
  my ($flag, $rest) = $b =~ /^(g?)\n(.*)$/s or die "ed: block?\n";
  my ($old, $new) = split /\n==\n/, $rest, 2; $new = '' unless defined $new; $new =~ s/\n$//; $old =~ s/\n$// if $rest !~ /\n==\n/;
  my $n = () = $t =~ /\Q$old\E/g;
  if ($n == 0 || (!$flag && $n != 1)) { print STDERR "ed: $f: $n matches of: " . substr($old, 0, 70) =~ s/\n/\\n/gr . "\n"; $bad = 1; next }
  $t =~ s/\Q$old\E/$new/g;
}
exit 1 if $bad;
$t =~ s/\n/\r\n/g if $crlf; open $h, '>:raw', $f or die; print $h $t; close $h;
