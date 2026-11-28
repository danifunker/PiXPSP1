#!/usr/bin/perl
# xpintl.pl INTL.INF NOSOURCE.LST [CARDDIR]: the intl.inf of the card (XP's, Unicode) as the port installs the
# language groups:
#  - a file of NOSOURCE.LST (no tree has its source) is named nowhere: not in the lists of files, not in
#    [SourceDisksFiles], and the registry lines of a keyboard layout whose IME is such a file go with it;
#  - the Japanese IME is MZ-IME (build/make-mzimeja.sh): mzimeja.ime in system32, its dictionaries, its pad
#    and its licence in %ProgramFiles%\mzimeja, where it looks for them; the layout E0010411, which XP gives
#    the IME of Office, names it.
# With CARDDIR, the names the INF still copies and the card does not have are listed (there should be none).
# Rewrites INTL.INF in place and says what it did.
use strict; use Encode;
my ($inf, $lst, $card) = @ARGV;
open(my $l, '<', $lst) or die "$lst: $!"; my %gone; while (<$l>) { s/#.*//; $gone{lc $_} = 1 for split ' ' } close $l;
open(my $f, '<:raw', $inf) or die "$inf: $!"; my $d; { local $/; $d = <$f> } close $f;
my $u16 = ($d =~ /^\xff\xfe/); $d = $u16 ? decode('UTF-16LE', substr($d, 2)) : decode('UTF-8', $d);
my @in = split /\r?\n/, $d, -1; my @out; my ($sec, %cut, $regcut, %key) = ('', (), 0);
# the keyboard layouts whose IME file is gone: all the lines of their key
for (@in) { $key{lc $1} = 1 if /Keyboard Layouts\\([0-9A-Fa-f]{8})"\s*,\s*"IME File"\s*,[^,]*,\s*"?([^",\s]+)/i && $gone{lc $2} && lc($1) ne 'e0010411' }
my $gonere = join('|', map { quotemeta } sort keys %gone);
my %mz = (
  jpn_ime => [qw(imepad.exe basic.dic name.dic postal.dat kanji.dat radical.dat mzimeja.txt)],
  jpn_ime_system_install => ['mzimeja.ime'], jpn_ime_system_remove => ['mzimeja.ime'],
);
my %did;
for (@in) {
  if (/^\s*\[(.+?)\]/) { $sec = lc $1; push @out, $_;
    if ($mz{$sec} && !$did{$sec}++) { push @out, @{$mz{$sec}} }
    next }
  my $t = $_; $t =~ s/\s*;.*//;
  # (a locale whose list of input locales names a layout that is gone: without it)
  if (%key) { my $k = join('|', sort keys %key); s/,\s*[0-9A-Fa-f]{4}:(?:$k)\b//gi }
  if ($sec eq 'destinationdirs' && /^\s*JPN_IME\s*=/i) { push @out, 'JPN_IME                 = 16422,mzimeja'; next }
  if ($sec =~ /^sourcedisksfiles/) {
    if ($t =~ /^\s*([^=\s]+)\s*=/ && $gone{lc $1}) { $cut{lc $1}++;
      if (lc $1 eq 'imjp81.ime') { (my $m = $_) =~ s/imjp81\.ime /mzimeja.ime/i; push @out, $m;
        for my $n (qw(imepad.exe basic.dic name.dic postal.dat kanji.dat radical.dat mzimeja.txt)) { (my $x = $_) =~ s/imjp81\.ime\s*/$n = /i; $x =~ s/= =/=/; push @out, $x } }
      next }
    push @out, $_; next }
  # the registry: the layout of the Japanese IME, and what belongs to the IME of Office
  if (/Keyboard Layouts\\E0010411"\s*,\s*"Ime File"/i) { s/imjp81\.ime/mzimeja.ime/i; push @out, $_; next }
  if (/Keyboard Layouts\\E0010411"\s*,\s*"Layout Display Name"/i) { push @out, 'HKLM,"SYSTEM\CurrentControlSet\Control\Keyboard Layouts\E0010411","Layout Display Name",,"@%SystemRoot%\system32\mzimeja.ime,-1024"'; next }
  if (/IMJPINST\.EXE|\\IMEJP\\8\.1/i) { $regcut++; next }
  # (a registry line that names a file that is gone, or the directory of one of the IMEs of Office)
  if (/^\s*;?\s*HK(LM|CR|CU|U)\b/i && (/(^|[\\",\s])($gonere)([",\s]|$)/io || /IME\\(PINTLGNT|TINTLGNT|CINTLGNT|IMJP8_1|CHSIME|CHTIME)\b/i || /IMEPad\\(1041|1028|2052)|IMEMIP\\0x0411/i)) { $regcut++; next }
  if (/Keyboard Layouts\\([0-9A-Fa-f]{8})"/ && $key{lc $1}) { $regcut++; next }
  if (/^\s*KLT_62\s*=/) { push @out, 'KLT_62                      = "Japanese Input System (MZ-IME)"'; next }
  # a list of files: the name is the first field
  if ($t =~ /^\s*([A-Za-z0-9_\-\$~]+\.[A-Za-z0-9_]{1,4})\s*(,|$)/ && $gone{lc $1}) { $cut{lc $1}++; next }
  push @out, $_;
}
my $o = join("\r\n", @out);
open($f, '>:raw', $inf) or die; print $f ($u16 ? "\xff\xfe" . encode('UTF-16LE', $o) : encode('UTF-8', $o)); close $f;
printf "   intl.inf: %d names of files without source taken out, %d registry lines, the layouts %s; the Japanese IME is mzimeja.ime\n",
  scalar(keys %cut), $regcut, join(' ', sort keys %key) || 'none';
if ($card) {
  # (the sections some CopyFiles line names, and in them the first field of each line)
  opendir(my $c, $card) or die "$card: $!"; my %have = map { (lc $_, 1) } readdir $c; my ($s, %copy, %m) = ('');
  for (@out) { my $t = $_; $t =~ s/\s*;.*//; if ($t =~ /^\s*CopyFiles\s*=\s*(.*)/i) { $copy{lc $_} = 1 for map { s/^\s+|\s+$//g; $_ } split /,/, $1 } }
  for (@out) { if (/^\s*\[(.+?)\]/) { $s = lc $1; next } next unless $copy{$s}; my $t = $_; $t =~ s/\s*;.*//;
    if ($t =~ /^\s*([^,\s]+)/) { my $n = lc $1; (my $z = $n) =~ s/.$/_/; $m{$n} = 1 unless $have{$n} || $have{$z} } }
  print "   intl.inf still copies, and the card has not: ", join(' ', sort keys %m), "\n" if %m; }
