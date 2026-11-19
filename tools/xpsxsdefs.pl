#!/usr/bin/perl
# The side by side defines of a component (SXS_MANIFEST_DEFINES of makefile.def:
# -DSXS_ASSEMBLY_VERSION="\"5.1.0.0\"" ...) as arguments for its resource compiler, one on a line:
# -DSXS_ASSEMBLY_VERSION="5.1.0.0", the value a string of its own, as RC gets it from makefile.def
# (SXS_RC_MANIFEST_DEFINES). In the manifest a resource script carries, version="SXS_ASSEMBLY_VERSION",
# it closes the string before it and opens the one after, and the quotes that meet are read as one each.
#   xpsxsdefs.pl < DEFINES > ARGUMENTS
use strict; use warnings;
local $/; my $d = <STDIN> // "";
while ($d =~ /-D(\w+)=(L?)"\\"([^"\\]*)\\""/g) { print "-D$1=$2\"$3\"\n" }
