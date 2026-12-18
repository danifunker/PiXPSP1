#!/usr/bin/perl
# typ.pl MONITOR-SOCKET [-env FILE VAR] TEXT...: type text into a QEMU guest through its monitor (sendkey), a US
# keyboard; "-env FILE VAR" types the value of VAR of the shell file FILE in the place of an argument, without it
# being shown anywhere. Arguments are joined by a space; a last argument "\n" presses Enter.
use strict; use IO::Socket::UNIX;
my $sock = shift; my @text;
while (@ARGV) { my $a = shift; if ($a eq '-env') { my ($f, $v) = (shift, shift); open my $h, '<', $f or die "no $f\n"; my $val; while (<$h>) { $val = $1 if /^\s*(?:export\s+)?\Q$v\E=(["']?)(.*)\1\s*$/ && defined($val = $2) } die "no $v\n" unless defined $val; push @text, $val } else { push @text, $a } }
my %sym = (' ' => 'spc', '-' => 'minus', '=' => 'equal', '.' => 'dot', ',' => 'comma', '/' => 'slash', '\\' => 'backslash', ';' => 'semicolon', "'" => 'apostrophe', '[' => 'bracket_left', ']' => 'bracket_right', '`' => 'grave_accent', "\n" => 'ret');
my %shift = ('!' => '1', '@' => '2', '#' => '3', '$' => '4', '%' => '5', '^' => '6', '&' => '7', '*' => '8', '(' => '9', ')' => '0', '_' => 'minus', '+' => 'equal', ':' => 'semicolon', '"' => 'apostrophe', '?' => 'slash', '<' => 'comma', '>' => 'dot', '{' => 'bracket_left', '}' => 'bracket_right', '|' => 'backslash', '~' => 'grave_accent');
my $s = IO::Socket::UNIX->new(Peer => $sock) or die "no monitor\n";
for my $c (split //, join(' ', @text)) {
    my $k = $c =~ /^[a-z0-9]$/ ? $c : $c =~ /^[A-Z]$/ ? 'shift-' . lc $c : exists $sym{$c} ? $sym{$c} : exists $shift{$c} ? "shift-$shift{$c}" : die "a character that cannot be typed\n";
    print $s "sendkey $k\n"; select(undef, undef, undef, 0.15);
}
sleep 1;
