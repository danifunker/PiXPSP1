#!/usr/bin/perl
# arm64chain.pl [-n] FILE...: in each FILE, give every "#elif defined(_ARM_)" branch of a conditional chain (and an
# "#if defined(_ARM_)" that opens one with further branches) an ARM64 branch before it: a copy of the ARM branch
# with the names of the platform changed (arm -> arm64, ARMNT -> ARM64, PROCESSOR_ARCHITECTURE_ARM -> ..._ARM64,
# .NTARM -> .NTARM64, Arm -> Arm64 in identifiers of the port). For the chains of the 32-bit port whose ARM64 case
# is the ARM one under the other name (platform directories, INF decorations, machine constants); a branch whose
# code differs is written by hand. -n: print what would be added, change nothing. Branches already followed or
# preceded by an _ARM64_ branch in the same chain are left alone. Line ends are kept.
use strict;
my $dry = (@ARGV && $ARGV[0] eq '-n') ? shift : '';
for my $file (@ARGV) {
    open my $h, '<:raw', $file or die "$file: $!\n"; my @l = <$h>; close $h;
    my @out; my $n = 0; my @stack;   # per open conditional: does it name _ARM64_ already
    # first pass: which chains (by the index of their opening line) already have an ARM64 branch
    my (%has, @open);
    for my $i (0..$#l) {
        if ($l[$i] =~ /^\s*#\s*if/) { push @open, $i; $has{$i} = 1 if $l[$i] =~ /_ARM64_|_M_ARM64/; }
        elsif ($l[$i] =~ /^\s*#\s*elif/) { $has{$open[-1]} = 1 if @open && $l[$i] =~ /_ARM64_|_M_ARM64/; }
        elsif ($l[$i] =~ /^\s*#\s*endif/) { pop @open; }
    }
    @open = ();
    for (my $i = 0; $i <= $#l; $i++) {
        my $x = $l[$i];
        if ($x =~ /^\s*#\s*if/) { push @open, $i; }
        elsif ($x =~ /^\s*#\s*endif/) { pop @open; }
        if ($x =~ /^(\s*#\s*)(el)?if(\s+defined\s*\(?\s*_(?:M_)?ARM_?\s*\)?\s*)(.*)$/s && !( @open && $has{$open[-1]} )) {
            my ($pre, $el, $tail) = ($1, $2, $4);
            # the branch: to the next #elif/#else/#endif of the same depth
            my $d = 0; my $j = $i + 1;
            for (; $j <= $#l; $j++) {
                if ($l[$j] =~ /^\s*#\s*if/) { $d++; next; }
                if ($l[$j] =~ /^\s*#\s*endif/) { last if $d == 0; $d--; next; }
                last if $d == 0 && $l[$j] =~ /^\s*#\s*(elif|else)/;
            }
            # an #if with no further branch is not a chain
            if (!$el && $l[$j] =~ /^\s*#\s*endif/) { push @out, $x; next; }
            my @b = @l[$i + 1 .. $j - 1];
            for (@b) {
                s/(->|\.)R11\b/${1}Fp/g; s/IMAGE_FILE_MACHINE_THUMB\b/IMAGE_FILE_MACHINE_ARM64/g;
                s/PROCESSOR_ARCHITECTURE_ARM\b/PROCESSOR_ARCHITECTURE_ARM64/g; s/IMAGE_FILE_MACHINE_ARMNT\b/IMAGE_FILE_MACHINE_ARM64/g;
                s/\bNTARM\b/NTARM64/g; s/_ARM\b/_ARM64/g; s/([a-z])Arm([A-Z])/$1Arm64$2/g;
                s/(["\\.])arm"/$1arm64"/g; s/"ARM"/"ARM64"/g; s/\.NTARM"/.NTARM64"/g;
                s/\(ARM[,:]? [^)]*\)|PiXP: [^\r\n]*//;
            }
            (my $first = $x) =~ s/_ARM_/_ARM64_/; $first =~ s/_M_ARM\b/_M_ARM64/; $first =~ s/\s*\/\/[^\r\n]*//;
            (my $second = $x) =~ s/^(\s*#\s*)if/$1elif/ unless $el;
            $second = $x if $el;
            push @out, $first, @b, $second; $n++;
            print "$file:", $i + 1, ":\n", map({ "  + $_" } $first, @b) if $dry;
            next;
        }
        push @out, $x;
    }
    next if $dry || !$n;
    open my $o, '>:raw', $file or die; print $o @out; close $o; print "$file: $n branch(es)\n";
}
