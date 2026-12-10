#!/usr/bin/perl
# hivelf.pl HIVE...: make the subkey lists of a registry hive file what its format version says they are.
# A hive of version 1.3 (what REGINI and text setup make) has its subkey lists as "lf" leaves, a cell and the
# first four characters of the name for each key; version 1.5 has "lh" leaves, a cell and a hash of the name.
# hivex (hivexregedit, which the test rigs merge .reg files with) writes "lh" leaves whatever the version of
# the hive. The kernel reads either kind anywhere, but when a full leaf is split it goes by the version of
# the hive (CmpSplitLeaf, UseHashIndex): an "lh" leaf of a 1.3 hive is then copied as if it had four bytes a
# key, and the next lookup takes a hash for a cell (a stop in the cache manager under CmpMapCmView during
# GUI setup on ARM64, 2026-12-10). This rewrites every "lh" leaf of a version 1.3 hive as "lf" in place: the
# entries have the same size; they are put in the order of the names in upper case, which an lf leaf is
# searched by.
use strict; use warnings;
for my $file (@ARGV) {
    open my $f, "+<:raw", $file or die "$file: $!\n"; local $/; my $d = <$f>;
    die "$file: not a hive\n" unless substr($d, 0, 4) eq "regf";
    my ($maj, $min) = unpack "VV", substr($d, 0x14, 8); my $len = unpack "V", substr($d, 0x28, 4);
    if ($min >= 5) { print "$file: version $maj.$min, left as it is\n"; next }
    my ($o, $n, $keys, $warn) = (0, 0, 0, 0);
    while ($o < $len) {
        my ($hs, $fo, $sz) = unpack "a4VV", substr($d, 0x1000 + $o, 12); last if $hs ne "hbin" || !$sz;
        my $c = $o + 0x20;
        while ($c < $o + $sz) {
            my $cs = unpack "l", substr($d, 0x1000 + $c, 4); my $size = abs $cs; last if $size < 8;
            if ($cs < 0 && substr($d, 0x1000 + $c + 4, 2) eq "lh") {
                my $cnt = unpack "v", substr($d, 0x1000 + $c + 6, 2);
                my @ent;
                for my $i (0 .. $cnt - 1) {
                    my $e = 0x1000 + $c + 8 + 8 * $i; my $child = unpack "V", substr($d, $e, 4);
                    my $nk = 0x1000 + $child + 4; die sprintf("%s: entry %d of the leaf at %x is no key\n", $file, $i, $c) unless substr($d, $nk, 2) eq "nk";
                    my $flags = unpack "v", substr($d, $nk + 2, 2); my $nl = unpack "v", substr($d, $nk + 0x48, 2);
                    my @name = $flags & 0x20 ? unpack("C*", substr($d, $nk + 0x4c, $nl)) : unpack("v*", substr($d, $nk + 0x4c, $nl));
                    # (as CmpAddToLeaf writes the hint: the characters up to the first that is no single byte)
                    my $hint = ""; for (@name[0 .. ($#name < 3 ? $#name : 3)]) { last if $_ > 0xff; $hint .= chr $_ } $hint = substr($hint . "\0\0\0\0", 0, 4);
                    # (the order of an lf leaf is that of the names in upper case, which the kernel searches by halves;
                    # hivex orders by lower case, and an underscore falls on the other side of the letters)
                    push @ent, [ $child, $hint, pack("n*", map { $_ < 0x100 ? ord(uc chr $_) : $_ } @name) ]; $keys++;
                }
                $warn++ if $cnt > 507;
                my $i = 0; for my $x (sort { $a->[2] cmp $b->[2] } @ent) { substr($d, 0x1000 + $c + 8 + 8 * $i, 8) = pack("V", $x->[0]) . $x->[1]; $i++ }
                substr($d, 0x1000 + $c + 4, 2) = "lf"; $n++;
            }
            $c += $size;
        }
        $o += $sz;
    }
    seek $f, 0, 0; print $f $d; close $f;
    print "$file: version $maj.$min, $n lh leaves made lf ($keys keys)" . ($warn ? ", $warn of them larger than an lf leaf may be" : "") . "\n";
}
