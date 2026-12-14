#!/usr/bin/perl
# ilkgen.pl: armasm64 source of the interlocked routines of Microsoft C for ARM64, for a64rt.lib. For ARMv8.0 (the
# Cortex-A72 of the Raspberry Pi 4 has no LSE atomics) Microsoft C 19.44 makes no instructions of _InterlockedIncrement
# and the rest, with or without #pragma intrinsic or <intrin.h>: it calls a routine of that name (with -arch:armv8.1
# it would write ldaddal and swp, which the A72 has not). The port's ntdll.dll exports the plain ones; programs also
# call _InterlockedExchange_acq, _InterlockedCompareExchange_rel, the 8- and 16-bit ones and the rest (SDL's
# spinlocks). Here all of them, each an exclusive load and store loop:
#   (none)  load-acquire, store-release, then dmb ish: a full barrier, as Windows has them
#   _acq    load-acquire           _rel  store-release           _nf  neither
# Return values as the compiler's intrinsics: the old value (Exchange, ExchangeAdd, CompareExchange, And, Or, Xor),
# the new one (Increment, Decrement, Add). *Pointer forms are the 64-bit ones.
use strict; use warnings;
my %sz = ('8' => ['b', 'w'], '16' => ['h', 'w'], '' => ['', 'w'], '64' => ['', 'x']);
my @ord = (['', 'ldaxr', 'stlxr', 1], ['_acq', 'ldaxr', 'stxr', 0], ['_rel', 'ldxr', 'stlxr', 0], ['_nf', 'ldxr', 'stxr', 0]);
# op => [returns new?, operation on r (old) with the operand in r1 into r3]
my %op = (
    Exchange => sub { "    mov $_[1]3, $_[1]1\n" },
    ExchangeAdd => sub { "    add $_[1]3, $_[1]2, $_[1]1\n" },
    Add => sub { "    add $_[1]3, $_[1]2, $_[1]1\n" },
    And => sub { "    and $_[1]3, $_[1]2, $_[1]1\n" },
    Or => sub { "    orr $_[1]3, $_[1]2, $_[1]1\n" },
    Xor => sub { "    eor $_[1]3, $_[1]2, $_[1]1\n" },
    Increment => sub { "    add $_[1]3, $_[1]2, #1\n" },
    Decrement => sub { "    sub $_[1]3, $_[1]2, #1\n" },
);
my %new = (Add => 1, Increment => 1, Decrement => 1);
my $out = "; ilk.asm: made by tools/apps64/rt/ilkgen.pl (see there)\n    AREA |.text|, CODE, READONLY, ALIGN=3\n";
my @names;
for my $s (sort keys %sz) {
    my ($b, $r) = @{$sz{$s}};
    for my $o (@ord) {
        my ($suf, $ld, $st, $full) = @$o;
        for my $name (sort keys %op) {
            next if ($name eq 'Increment' || $name eq 'Decrement' || $name eq 'Add') && $s eq '8';
            my @n = ("_Interlocked$name$s$suf");
            push @n, "_Interlocked${name}Pointer$suf" if $s eq '64' && $name eq 'Exchange';
            # x0 the address, x1 the operand; x2 the old value, x3 the new, w4 the status of the store
            my $body = "1\n    $ld$b ${r}2, [x0]\n" . $op{$name}->($s, $r) . "    $st$b w4, ${r}3, [x0]\n    cbnz w4, %b1\n";
            $body .= "    dmb ish\n" if $full;
            $body .= "    mov ${r}0, ${r}" . ($new{$name} ? 3 : 2) . "\n    ret\n";
            for my $n (@n) { push @names, $n; $out .= "\n    EXPORT $n\n$n PROC\n$body    ENDP\n"; }
        }
        # CompareExchange(address, exchange, comparand): the old value; stored only when it equals the comparand
        my @n = ("_InterlockedCompareExchange$s$suf");
        push @n, "_InterlockedCompareExchangePointer$suf" if $s eq '64';
        my $ext = $b eq 'b' ? "    uxtb w2, w2\n" : $b eq 'h' ? "    uxth w2, w2\n" : '';
        my $body = $ext . "1\n    $ld$b ${r}3, [x0]\n    cmp ${r}3, ${r}2\n    bne %f2\n    $st$b w4, ${r}1, [x0]\n    cbnz w4, %b1\n"
                 . ($full ? "    dmb ish\n" : '') . "    mov ${r}0, ${r}3\n    ret\n2\n    clrex\n" . ($full ? "    dmb ish\n" : '')
                 . "    mov ${r}0, ${r}3\n    ret\n";
        for my $n (@n) { push @names, $n; $out .= "\n    EXPORT $n\n$n PROC\n$body    ENDP\n"; }
    }
}
print $out, "\n    END\n";
print STDERR scalar(@names), " routines\n";
