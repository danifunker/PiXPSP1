# look.pl PPM: "GREY R G B SIG": the share of the middle of the screen in the face colour of XP (a dialog), the
# mean colour of the screen, and the picture of the title band of a setup wizard page (x 410..839, y 212..270)
use Digest::MD5 qw(md5_hex);
open F, "<:raw", $ARGV[0] or exit; local $/; my $d = <F>; $d =~ s/^P6\s+(\d+)\s+(\d+)\s+255\s//s or exit; my ($w, $h) = ($1, $2);
my ($grey, $n, $r, $g, $b, $m) = (0, 0, 0, 0, 0, 0);
for (my $y = 150; $y < $h - 150; $y += 8) { for (my $x = 200; $x < $w - 100; $x += 8) { my ($p, $q, $s) = unpack "C3", substr $d, ($y * $w + $x) * 3, 3; $n++; $grey++ if abs($p - 212) < 6 && abs($q - 208) < 6 && abs($s - 200) < 6 } }
for (my $i = 0; $i < length($d) - 3; $i += 3 * 499) { my ($p, $q, $s) = unpack "C3", substr $d, $i, 3; $r += $p; $g += $q; $b += $s; $m++ }
my $s = ""; for my $y (212 .. 270) { $s .= substr($d, ($y * $w + 410) * 3, 430 * 3) }
printf "%d %d %d %d %s\n", $n ? 100 * $grey / $n : 0, $m ? $r / $m : 0, $m ? $g / $m : 0, $m ? $b / $m : 0, md5_hex($s);
