#!/usr/bin/perl
# mkavirle.pl OUT [W H FRAMES FPS]: an AVI of 8-bit frames compressed with Microsoft RLE (BI_RLE8, handler "mrle"):
# horizontal colour bands and a white bar that moves; every frame a key frame, each line encoded as runs.
# For trying the decompressor (msrle32.dll) under the players.
use strict; my ($out, $w, $h, $n, $fps) = @ARGV; $w ||= 160; $h ||= 120; $n ||= 40; $fps ||= 10;
sub chunk { my ($id, $d) = @_; $id . pack("V", length $d) . $d . (length($d) & 1 ? "\0" : "") }
sub list { my ($type, $d) = @_; "LIST" . pack("V", 4 + length $d) . $type . $d }
my $pal = join "", map { pack "C4", $_, 255 - $_, ($_ * 3) & 255, 0 } 0 .. 254; $pal .= pack "C4", 255, 255, 255, 0;
my (@frames, $max);
for my $f (0 .. $n - 1) { my $d = "";
  for my $y (0 .. $h - 1) { my @px = map { abs($_ - ($f * $w / $n)) < 6 ? 255 : int(254 * $y / $h) } 0 .. $w - 1; my $x = 0;
    while ($x < $w) { my $c = $px[$x]; my $r = 1; $r++ while $x + $r < $w && $px[$x + $r] == $c && $r < 255; $d .= pack "C2", $r, $c; $x += $r }
    $d .= "\0\0" }                      # end of line
  $d .= "\0\1";                         # end of bitmap
  push @frames, $d; $max = length $d if length $d > $max }
my $avih = pack "V14", int(1000000 / $fps), $max * $fps, 0, 0x10, $n, 0, 1, $max, $w, $h, 0, 0, 0, 0;
my $strh = "vids" . "mrle" . pack("V v v V V V V V V V V v4", 0, 0, 0, 0, 1, $fps, 0, $n, $max, 0xffffffff, 0, 0, 0, $w, $h);
my $strf = pack("V l l v v V V l l V V", 40, $w, $h, 1, 8, 1, $max, 0, 0, 256, 0) . $pal;
my $hdrl = list("hdrl", chunk("avih", $avih) . list("strl", chunk("strh", $strh) . chunk("strf", $strf)));
my ($movi, $idx) = ("", "");
for my $d (@frames) { $idx .= "00dc" . pack("V3", 0x10, 4 + length $movi, length $d); $movi .= chunk("00dc", $d) }
my $body = "AVI " . $hdrl . list("movi", $movi) . chunk("idx1", $idx);
open my $o, ">:raw", $out or die; print $o "RIFF", pack("V", length $body), $body; close $o;
