#!/usr/bin/perl
# xpownfirst.pl LINK.ERR MAP LIB...: what an image defines itself and the link took of the C run-time DLL.
#
# The port links the images of the Windows subsystem with -force:multiple (make-xplib.sh says why), so a
# second definition of a symbol is a warning, LNK4006, and the first one the linker met is the one the
# image has. XP's own link has no such option: there a library of the component that defines operator
# new (wininet's common.lib, util.obj: LocalAlloc) is the only definition, or the link fails. The port's
# link meets the C run-time's first, because msvcrtxp.lib (base\crtsup, vecnew.obj) gives the operator
# new[] the compiler of today calls and names operator new from there, a place from which the search
# reaches msvcrt.lib before it comes round to the libraries of the component. The image then allocates
# with one heap and frees with another: wininet's "delete" of a string NewString made with LocalAlloc
# went to the heap of msvcrt.dll, and regsvr32 died in RtlAllocateHeap at the first logon of a user.
#
# Output, one line each, for make-xplib.sh to link once more with:
#   X <library> <member>   an object of a library of the component whose definition lost to the run-time
#                          DLL (LNK4006): to be linked as an object, before every library
#   I <symbol>             operator new or delete bound to the run-time DLL in the map although a library
#                          linked before the run-time defines it (its object was never loaded): -include
use strict;
my ($err, $map, @libs) = @ARGV;
my $crt = qr/^(?:again_)?(?:msvcrt|msvcrtxp|msvcrtd|msvcprt|msvcirt|libc|libcmt|libcp|libcpmt|libcntpr|ntdll|kernel32)\.lib$/i;
my %path; for (@libs) { next if /^-/; (my $b = lc $_) =~ s{.*/}{}; $path{$b} //= $_ }
my (%x, %lost);
if (open my $h, "<", $err) {
    while (<$h>) {
        s/\r//g;
        next unless /^(\S+\.lib)\(([^)]+)\) : warning LNK4006: (.*) already defined in (\S+\.lib)\(([^)]+)\); second definition ignored/i;
        my ($lib, $mem, $sym, $first) = (lc $1, $2, $3, lc $4);
        next if $lib =~ $crt || $lib eq "objs.lib";
        next unless $first =~ /^(?:again_)?(?:msvcrt|msvcrtxp)\.lib$/;
        $sym = $1 if $sym =~ /\((\?[^)\s]+)\)$/;
        $lost{$sym} = 1;
        next unless $path{$lib};
        $x{"$path{$lib} $mem"} = 1;
    }
}
print "X $_\n" for sort keys %x;
# operator new and delete, scalar and array, that the map binds to the run-time DLL
my %want;
if (open my $h, "<", $map) {
    while (<$h>) { $want{$1} = 1 if /^\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\?\?(?:2|3|_U|_V)\@YA(?:PAXI|XPAX|PEAX_K|XPEAX)\@Z)\s+[0-9a-f]{8}(?:[0-9a-f]{8})?\s+f?\s*msvcrt\w*:msvcrt\.dll/i }
}
delete $want{$_} for keys %lost;
exit 0 unless %want;
# the libraries linked before the C run-time: the symbols their first linker member lists
for my $l (@libs) {
    next if $l =~ /^-/; (my $b = $l) =~ s{.*/}{};
    last if $b =~ $crt;
    open my $h, "<:raw", $l or next;
    my ($mg, $hd, $d);
    read($h, $mg, 8) == 8 && $mg eq "!<arch>\n" or next;
    read($h, $hd, 60) == 60 or next;
    next unless substr($hd, 0, 16) =~ m{^/ };
    my $sz = substr($hd, 48, 10) + 0;
    read($h, $d, $sz) == $sz or next;
    my $n = unpack("N", $d);
    my %def = map { $_ => 1 } split /\0/, substr($d, 4 + 4 * $n);
    for (sort keys %want) { if ($def{$_}) { print "I $_\n"; delete $want{$_} } }
}
