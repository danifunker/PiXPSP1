#!/usr/bin/perl
# The side by side defines of a component (SXS_MANIFEST_DEFINES of makefile.def:
# -DSXS_ASSEMBLY_VERSION="\"5.1.0.0\"" ...) as #define lines for its resource script, where each
# stands inside a string: version="SXS_ASSEMBLY_VERSION" of the manifest shell32.rc carries. The
# value is a string of its own, "5.1.0.0", as RC gets it from makefile.def (SXS_RC_MANIFEST_DEFINES):
# it closes the string before it and opens the one after, and the quotes that meet are read as one each.
#   xpsxsdefs.pl < DEFINES > FILE.h
use strict; use warnings;
local $/; my $d = <STDIN> // "";
while ($d =~ /-D(\w+)=(L?)"\\"([^"\\]*)\\""/g) { print "#define $1 $2\"$3\"\n" }
