#!/usr/bin/perl
# vcxfiles.pl PROJ.vcxproj 'Config|Platform' : the ClCompile files of a project built in that configuration
use strict; my ($p,$c)=@ARGV; local $/; open my $f,'<',$p or die "$p: $!"; my $x=<$f>;
while ($x =~ m{<ClCompile\s+Include="([^"]+)"\s*(/>|>(.*?)</ClCompile>)}sg) {
  my ($n,$b)=($1,$3//''); my $ex=0;
  while ($b =~ m{<ExcludedFromBuild\s+Condition="[^"]*'\Q$c\E'[^"]*">\s*true\s*</ExcludedFromBuild>}sg) { $ex=1 }
  if ($b =~ m{<ExcludedFromBuild>\s*true}s) { $ex=1 }
  $n =~ s{\\}{/}g; print "$n\n" unless $ex }
