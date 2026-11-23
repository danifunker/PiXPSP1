#!/usr/bin/perl
# xpmklibs.pl TARGET... < makefile.inc (flat): the libraries a component's makefile.inc makes in
# pass 1 beside its own (NTTARGETFILES of a LIBRARY: cmole32.lib of ole32\common, of rwlock.cxx
# compiled once more with other defines and common.lib, "lib /out:$@ $**"). For build/make-xplib.sh:
#   L name.lib                     a library to make, then what goes in it:
#   O name.obj source -Dx -Dy      an object: the source compiled with the defines of its recipe
#   A name.lib                     a library of the component (or name.obj, an object of NTTARGETFILES)
# A target that names no file (all_common) stands for its dependents.
use strict;
my (%deps, %rec, $cur);
my $text = do { local $/; <STDIN> };
$text =~ s/\r//g; $text =~ s/\\\n/ /g;
for (split /\n/, $text) {
    if (/^([^\s#!][^:=]*?)\s*:(?!=)\s*(.*)$/) { $cur = base($1); $deps{$cur} = [ split ' ', $2 ]; $rec{$cur} = ''; next }
    if (/^\s+\S/ && defined $cur) { $rec{$cur} .= "$_\n"; next }
    $cur = undef if /^\S/;
}
sub base { my $n = lc shift; $n =~ tr{\\}{/}; $n =~ s{.*/}{}; $n =~ s/"//g; $n }
my (%seen, @libs);
sub want {
    my $t = base(shift);
    return if $seen{$t}++;
    # (or one its recipe copies of an object, "copy $? $@": mmpguid.lib of inetcore\mshtml\src\time\idl, the
    # object under the name of a library, which the linker takes as the object: a library of that object)
    if ($t =~ /\.lib$/) { push @libs, $t if exists $deps{$t} && $rec{$t} =~ /^\s*(?:-?lib|copy)\s/mi }
    elsif ($t !~ /\./) { want($_) for @{$deps{$t} || []} }
}
want($_) for @ARGV;
for my $l (@libs) {
    my @out = ("L $l");
    my $ok = 1;
    for my $d (@{$deps{$l}}) {
        my $b = base($d);
        if ($b =~ /\.lib$/) { push @out, "A $b" }
        elsif ($b =~ /\.obj$/ && $deps{$b} && @{$deps{$b}}) {
            my $src = $deps{$b}[0]; $src =~ tr{\\}{/};
            my @d = $rec{$b} =~ /(?<=\s)[-\/]D([A-Za-z_][A-Za-z0-9_]*(?:=[^\s"]+)?)/g;
            push @out, "O $b $src " . join(' ', map { "-D$_" } @d);
        # (an object of no rule here: one of the objects of NTTARGETFILES the build compiles beside the
        # libraries, mstimep_i.obj of prxyguid.lib in time\idlproxy, of the source MIDL made)
        } elsif ($b =~ /\.obj$/) { push @out, "A $b" }
        else { $ok = 0 }
    }
    print "$_\n" for $ok ? @out : ();
}
