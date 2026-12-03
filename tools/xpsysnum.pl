#!/usr/bin/perl
# xpsysnum.pl X86DLL ARMDLL: the number of each system service stub the two DLLs export under one name
# (ntdll.dll: Nt* and Zw*; user32.dll and gdi32.dll: the few they export), the x86 one of the XP CD
# ("mov eax, n; mov edx, 7ffe0300h; call edx") against the port's ("movw r12, #n; svc"). arm!32
# (ARM32.md) passes a service of the x86 side on under its own number: the two tables have to agree.
# Prints the stubs that differ and a count; ends with 1 when any differs.
use strict;
sub pe { my $f=shift; open my $h,'<',$f or die "$f: $!"; binmode $h; local $/; my $d=<$h>;
  my $pe=unpack('V',substr($d,0x3c,4)); my $ns=unpack('v',substr($d,$pe+6,2)); my $oh=unpack('v',substr($d,$pe+20,2));
  my $base=unpack('V',substr($d,$pe+24+28,4)); my ($erva)=unpack('V',substr($d,$pe+24+96,4)); my @s;
  for my $i(0..$ns-1){ my $o=$pe+24+$oh+40*$i; my($vs,$va,$rs,$ro)=unpack('V4',substr($d,$o+8,16)); push @s,[$va,$vs>$rs?$vs:$rs,$ro]; }
  my $off=sub{ my $r=shift; for(@s){ return $r-$_->[0]+$_->[2] if $r>=$_->[0] && $r<$_->[0]+$_->[1]; } die "rva $r" };
  my $e=$off->($erva); my($nf,$nn,$af,$an,$ao)=unpack('V5',substr($d,$e+20,20)); my %x;
  for my $i(0..$nn-1){ my $nr=unpack('V',substr($d,$off->($an)+4*$i,4)); my $name=unpack('Z*',substr($d,$off->($nr),80));
    my $ord=unpack('v',substr($d,$off->($ao)+2*$i,2)); my $fr=unpack('V',substr($d,$off->($af)+4*$ord,4)); $x{$name}=[$fr,eval{$off->($fr)}]; }
  return (\$d,\%x); }
my($xd,$xe)=pe($ARGV[0]); my($ad,$ae)=pe($ARGV[1]); my($same,$diff,$only)=(0,0,0);
for my $n(sort keys %$xe){ next unless defined $xe->{$n}[1]; my $c=substr($$xd,$xe->{$n}[1],12);
  next unless $c=~/^\xb8(....)\xba\x00\x03\xfe\x7f\xff\xd2/s; my $xn=unpack('V',$1);
  my $a=$ae->{$n}; if(!$a||!defined $a->[1]){ $only++; print "x86 only: $n $xn\n"; next; }
  my($w1,$w2)=unpack('v2',substr($$ad,($a->[1]&~1),4));   # movw r12,#imm16: f240 0c00 pattern
  my $imm=(($w1&0xf)<<12)|((($w1>>10)&1)<<11)|((($w2>>12)&7)<<8)|($w2&0xff);
  if(($w1&0xfbf0)!=0xf240||(($w2>>8)&0xf)!=12){ print "arm not a stub: $n\n"; $only++; next; }
  if($imm==$xn){$same++}else{$diff++; print "DIFF $n x86 $xn arm $imm\n" if $diff<15;} }
print "same $same, different $diff, x86 only $only\n";
exit($diff ? 1 : 0);
