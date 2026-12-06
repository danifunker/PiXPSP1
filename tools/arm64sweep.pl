#!/usr/bin/perl
# arm64sweep.pl NTROOT XPTREE [-n] DIR...: ARM64 beside AMD64 in the tests of XP's sources that name both
# 64-bit machines.
#
# XP's sources say "a 64-bit machine" as "#if defined(_IA64_) || defined(_AMD64_)" (or _M_IA64, _M_AMD64)
# in some two hundred files. An ARM64 build takes the other branch of each, the 32-bit one, and most of the
# time compiles: MIDL's stubs, the context handle markers of RPC and the register type of the NDR engine
# were found that way. This makes, for every file under the DIRs of the tree (relative to XPTREE) that has
# such a test on a preprocessor line, the port's version of the file with ARM64 in the test:
#
#   defined(_AMD64_)    ->  (defined(_AMD64_) || defined(_ARM64_))
#   !defined(_AMD64_)   ->  (!defined(_AMD64_) && !defined(_ARM64_))
#
# (in parentheses, so that the test means the same whatever is around it), _M_ARM64 where the line has
# _M_AMD64. Only lines that name IA64 too are changed: a test of AMD64 alone is about AMD64. The port's
# version is ported/<path> with its .ntdiff (tools/ntdiff.pl), or the one that is there already. Not
# touched: base\ntos, base\boot, base\hals (the port's kernel, loader and HAL have their own files),
# the headers the header pass of the build makes (ARM64SWEEP_SKIP names a list of them, paths of the tree),
# a public header that base\published makes of a .w file (the .w is changed), .w files elsewhere (the
# build takes the public copies), and a line that names ARM64 already.
#
# -n: only say what would change. NTROOT is the root ntdiff.pl takes ("nt/..." is the tree).
use strict;
my ($ntroot, $tree, @dirs) = @ARGV; my $dry = 0;
@dirs = grep { $_ eq '-n' ? ($dry = 1, 0) : 1 } @dirs;
die "usage: arm64sweep.pl NTROOT XPTREE [-n] DIR...\n" unless @dirs;
my $repo = `git rev-parse --show-toplevel`; chomp $repo; chdir $repo or die;
my %published; # the public headers base\published makes
if (opendir my $d, "$tree/base/published") { for (readdir $d) { $published{lc "$1.h"} = 1 if /^(.*?)(?:_h)?\.w$/i; } }
my %skip; if ($ENV{ARM64SWEEP_SKIP}) { open my $s, "<", $ENV{ARM64SWEEP_SKIP} or die; while (<$s>) { chomp; $skip{lc $_} = 1 } }
my ($files, $lines, $new) = (0, 0, 0);
for my $dir (@dirs) {
    open my $f, '-|', 'grep', '-rIlE', '^\s*#\s*(if|elif).*(_IA64_|_M_IA64)', "$tree/$dir",
        '--include=*.h', '--include=*.hxx', '--include=*.hpp', '--include=*.c', '--include=*.cxx', '--include=*.cpp',
        '--include=*.w', '--include=*.inc', '--include=*.idl', '--include=*.x', '--include=*.rc' or die;
    while (my $p = <$f>) {
        chomp $p; (my $rel = $p) =~ s{^\Q$tree\E/}{};
        next if $rel =~ m{^base/(ntos|boot|hals)/}i;
        next if $skip{lc $rel};
        next if $rel =~ m{\.w$}i && $rel !~ m{^base/published/}i;
        next if $rel =~ m{^public/sdk/inc/([^/]+)$}i && $published{lc $1};
        my $port = "ported/$rel";
        # the text as the port has it now
        my $have = -e "$port.ntdiff";
        if ($have && !$dry) { system("rm -f '$port'; perl tools/ntdiff.pl apply '$ntroot' '$port.ntdiff' > /dev/null; chmod u+w '$port'") }
        my $src = ($have && -e $port) ? $port : $p;
        open my $h, '<', $src or next; binmode $h; my @l = <$h>; close $h;
        my $n = 0;
        for (@l) {
            next unless /^\s*#\s*(if|elif)\b/;
            next unless /_IA64_|_M_IA64/ && /_AMD64_|_M_AMD64/;
            next if /_ARM64_|_M_ARM64/;
            my $c = 0;
            $c += s{(!\s*)?defined\s*(\(\s*)?(_M_AMD64|_AMD64_)(?(2)\s*\))}{
                my $a = $3 eq '_M_AMD64' ? '_M_ARM64' : '_ARM64_';
                $1 ? "(!defined($3) && !defined($a))" : "(defined($3) || defined($a))" }ge;
            $n += $c ? 1 : 0;
        }
        next unless $n;
        $files++; $lines += $n; $new++ unless $have;
        print(($have ? "  " : "+ "), "$rel: $n\n");
        next if $dry;
        if (!$have) { (my $d = $port) =~ s{/[^/]+$}{}; system('mkdir', '-p', $d); }
        open my $o, '>', $port or die "$port: $!"; binmode $o; print $o @l; close $o;
        if ($have) { system('perl', 'tools/ntdiff.pl', 'update', $ntroot, "$port.ntdiff") == 0 or die "update $port" }
        else {
            system('perl', 'tools/ntdiff.pl', 'make', $ntroot, $port, "nt/$rel") == 0 or die "make $port";
            open my $g, '<', '.gitignore'; my $ign = grep { $_ eq "/$port\n" } <$g>; close $g;
            unless ($ign) { open my $a, '>>', '.gitignore'; print $a "/$port\n"; close $a; }
        }
    }
}
print "$files files, $lines lines", ($dry ? " (not written)" : ", $new new versions"), "\n";
