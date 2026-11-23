# fixpc32.pl FILE.o: objcopy's COFF to ELF i386 keeps the REL32 addends of COFF (relative to the end of
# the field) as R_386_PC32 (relative to its start): subtract 4 from each such field
use strict; my $f = shift; open my $h, '+<:raw', $f or die; local $/; my $d = <$h>;
my ($shoff) = unpack 'V', substr($d, 0x20, 4); my ($shentsize, $shnum) = unpack 'vv', substr($d, 0x2e, 4);
my @sh; for my $i (0 .. $shnum - 1) { my @f = unpack 'V10', substr($d, $shoff + $i * $shentsize, 40); push @sh, \@f }
my $n = 0;
for my $s (@sh) { my ($name, $type, $flags, $addr, $off, $size, $link, $info) = @$s; next unless $type == 9;   # SHT_REL
  my $t = $sh[$info]; for (my $o = 0; $o < $size; $o += 8) { my ($roff, $rinfo) = unpack 'VV', substr($d, $off + $o, 8);
    next unless ($rinfo & 0xff) == 2; my $p = $t->[4] + $roff; my $v = unpack 'V', substr($d, $p, 4); substr($d, $p, 4) = pack 'V', ($v - 4) & 0xffffffff; $n++ } }
seek $h, 0, 0; print $h $d; close $h; print "$f: $n PC32 fields\n";
