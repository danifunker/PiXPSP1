#!/usr/bin/perl
# xpdefdeco.pl MAP DEF [THUNKS.asm]: the exports of DEF that are C++ functions, which a .def names
# undecorated while what links the DLL names them decorated. XP's librarian matches the two itself,
# in the objects of the DLL it is given with the .def; the port makes import libraries before the
# objects (build/make-xplib.sh), so it takes the decorated name from the map of the image's last link:
#  - an export by ordinal alone (NONAME) gets the decorated name in DEF (edited in place), the ordinal
#    being all the loader uses: GetTemplateInfoFromHandle @550 NONAME of shlwapi;
#  - an export by name keeps its name (the loader binds by it), and THUNKS.asm gets a jump of the
#    decorated name to it, for the import library: AccRewriteSetNamedRights of ntmarta, which scesrv
#    calls as a C++ function.
# The first build of such a DLL has no map yet: its import library is right from the second on.
use strict;
my ($map, $def, $asm) = @ARGV;
my (%pub, %deco);
open(my $m, '<', $map) or exit 0;
while (<$m>) {
    next unless /^ [0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+[0-9a-f]{8}(?:[0-9a-f]{8})?\s/;
    my $s = $1; $pub{$s} = 1;
    push @{$deco{$1}}, $s if $s =~ /^\?([A-Za-z_]\w*)\@\@Y/;
}
open(my $d, '<', $def) or die "$def: $!\n"; my @l = <$d>; close $d;
my ($in, $n, @thunk, %thunked) = (0, 0);
for (@l) {
    $in = 1 if /^\s*EXPORTS\b/i;
    next unless $in;
    if (/^(\s*)([A-Za-z_]\w*)(\s+\@\s*\d+\s+NONAME\b.*)$/s) {
        my ($sp, $name, $rest) = ($1, $2, $3);
        next if $pub{$name} || !$deco{$name} || @{$deco{$name}} != 1;
        $_ = "$sp$deco{$name}[0]$rest"; $n++;
    } elsif (/^\s*([A-Za-z_]\w*)\s*(?:\@\s*\d+\s*)?(?:;.*)?$/) {
        my $name = $1;
        # (once: a .src may name it in each branch of its machine conditions, CompileFileViaDLL of mofd.src)
        next if $pub{$name} || !$deco{$name} || @{$deco{$name}} != 1 || $thunked{$name}++;
        push @thunk, [ $deco{$name}[0], $name ];
    }
}
if ($n) { open($d, '>', $def) or die "$def: $!\n"; print $d @l; close $d }
# (x86, the x86 side of WOW64, gets no jumps: its names carry the calling convention, which the .def does not say,
# and nothing of the x86 build calls an export of another DLL by its C++ name so far)
if (defined $asm && @thunk && ($ENV{A} // "") ne "i386") {
    open(my $a, '>', $asm) or die "$asm: $!\n";
    my $gas = ($ENV{A} // "") eq "riscv64";    # (the assembler of LLVM: another comment, no END)
    print $a +($gas ? "//" : ";"), " the C++ names of exports by name, for the import library (tools/xpdefdeco.pl)\n";
    for (@thunk) {
        my ($dn, $name) = @$_;
        if ($gas) { print $a "        .text\n        .globl  \"$dn\"\n\"$dn\":\n        tail    $name\n\n"; next }
        # (ARM64, the A of the build: no Thumb attribute, and the branch of the machine)
        if (($ENV{A} // "") eq "arm64") { print $a "        AREA    |.text|, CODE, READONLY\n        EXPORT  |$dn|\n        IMPORT  $name\n|$dn| PROC\n        b       $name\n        ENDP\n\n"; }
        else { print $a "        AREA    |.text|, CODE, READONLY, THUMB\n        EXPORT  |$dn|\n        IMPORT  $name\n|$dn| PROC\n        b.w     $name\n        ENDP\n\n"; }
    }
    print $a "        END\n" unless $gas;
}
