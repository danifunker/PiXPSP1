#!/usr/bin/perl
# mfcdef64.pl: an export list of the MFC library for ARM64, made of the port's list for ARM (the Alpha
# list of Visual C++ 6.0 with the names the ARM compiler gives, tools/mfcdef.pl) and the names the ARM64
# compiler gave the same functions and data. A decorated name of a 64-bit machine differs in every
# pointer and reference (the E of __ptr64) and wherever the headers have a type that follows the size of
# a pointer (INT_PTR, UINT_PTR, DWORD_PTR, LONG_PTR), which also renumbers the back references of a name:
# so the names are not rewritten but matched, each undecorated (llvm-undname) and compared without
# __ptr64 and, where that finds nothing, with the integer types of 32 and 64 bits taken as one.
#
#   mfcdef64.pl ARM.DEF SYMBOLS > ARM64.DEF
#       SYMBOLS: the external names the ARM64 objects of the library define, one in a line
#       (llvm-nm --defined-only --extern-only -j over obj/xp/objs/enduser/mfc42/mfc42/*.obj)
#   An entry no object has a name for is left out and listed on stderr; the ordinals stay.
use strict; use warnings;
my ($def, $syms) = @ARGV; die "usage: mfcdef64.pl ARM.DEF SYMBOLS\n" unless $syms;
my $UND = $ENV{UNDNAME} || (grep { -x } map { "/usr/bin/$_" } qw(llvm-undname llvm-undname-18 llvm-undname-17 llvm-undname-16))[0] or die "no llvm-undname\n";

sub undname {
    my @n = @_; my %u; return \%u unless @n;
    my $tmp = "/tmp/mfcdef64.$$"; open my $t, ">", $tmp or die; print $t "$_\n" for @n; close $t;
    open my $p, "-|", "$UND < $tmp 2>&1" or die; local $/ = "\n\n";
    while (my $rec = <$p>) { my ($m, $d) = split /\n/, $rec; next unless defined $d; $u{$m} = $d unless $d =~ /^error:/ }
    close $p; unlink $tmp; \%u
}
# the undecorated text without what the size of a pointer adds
sub k1 { my $s = shift; $s =~ s/ ?__ptr64//g; $s =~ s/\s+/ /g; $s }
# and with the integer types that follow that size taken as one
sub k2 { my $s = k1(shift); $s =~ s/\bunsigned __int64\b/unsigned int/g; $s =~ s/\b__int64\b/int/g; $s =~ s/\bunsigned long\b/unsigned int/g; $s =~ s/\blong\b/int/g; $s }

open my $s, "<", $syms or die "$syms: $!"; my @s64 = grep { /^\?/ } map { s/\s+$//r } <$s>; close $s;
my %seen; @s64 = grep { !$seen{$_}++ } @s64;
my $u64 = undname(@s64); my (%by1, %by2);
for my $m (@s64) { my $d = $u64->{$m} or next; push @{ $by1{ k1($d) } }, $m; push @{ $by2{ k2($d) } }, $m }

open my $d, "<", $def or die "$def: $!"; my @lines = <$d>; close $d;
my @n32 = map { /^\s+(?:\w+=)?(\?\S+)/ ? $1 : () } @lines; my $u32 = undname(@n32);
my ($same, $exact, $loose, $gone) = (0, 0, 0, 0); my %used;
for (@lines) {
    # (a plain name given to a decorated one, "xxxyyyzzz=??0COleVariant@@QAA@PBDG@Z @ 540 NONAME": the
    # decorated one by its exact text, or the entry is left out)
    if (/^(\s+\w+=)(\?\S+)(.*)$/s) {
        my ($l, $n, $r) = ($1, $2, $3); my $t = $u32->{$n}; my $c = defined $t ? $by1{ k1($t) } : undef;
        if ($seen{$n}) { print } elsif ($c && @$c == 1) { print "$l$c->[0]$r"; $exact++ } else { $gone++; print STDERR "left out: $l$n\n" }
        next;
    }
    unless (/^(\s+)(\?\S+)(.*)$/s) { print; next }
    my ($lead, $name, $rest) = ($1, $2, $3); my $t = $u32->{$name};
    my $to;
    if ($seen{$name}) { $to = $name; $same++ }                                # (no pointer in it: data, a function of integers)
    elsif (!defined $t) { }
    elsif ((my $c = $by1{ k1($t) }) && @{ $by1{ k1($t) } } == 1) { $to = $c->[0]; $exact++ }
    else {
        my $c = $by2{ k2($t) } || [];
        # among several (overloads that differ in an integer type alone) the one not yet taken whose exact text is nearest
        my @free = grep { !$used{$_} } @$c;
        if (@free == 1) { $to = $free[0]; $loose++ }
        elsif (@free > 1) { my $want = k1($t); my ($best) = sort { diff($want, k1($u64->{$a})) <=> diff($want, k1($u64->{$b})) } @free; $to = $best; $loose++ }
    }
    if (defined $to && !$used{$to}++) { print "$lead$to$rest" }
    else { $gone++; print STDERR "left out: $name" . (defined $t ? "  ($t)" : "") . "\n" }
}
print STDERR "mfcdef64: $same names unchanged, $exact matched without __ptr64, $loose by integer size, $gone left out\n";

# the number of words that differ between two texts of the same shape
sub diff { my @a = split / /, shift; my @b = split / /, shift; my $n = abs(@a - @b); for my $i (0 .. ($#a < $#b ? $#a : $#b)) { $n++ if $a[$i] ne $b[$i] } $n }
