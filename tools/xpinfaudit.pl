#!/usr/bin/perl
# The INFs of a setup card, checked for ARM (the user, 2026-11-26, after iis.inf: "have a look at all the inf
# files and make sure arm files are in there ... I would rather have files that are missing/built than
# undefined INF files"). An INF of the CD is written for x86, ia64 and amd64; setupapi on ARM reads
#   [SourceDisksNames.arm], else [SourceDisksNames]        (and the same of SourceDisksFiles)
#   [section.NTARM], else [section.NT], else [section]
# and an INF that has only the decorated sections of other processors has, on ARM, no source for its files
# ("Setup was unable to build the list of files to copy ... 0x7b") or nothing to install.
#
#   xpinfaudit.pl INFDIR CARDNAMES [-v]     INFDIR: the INFs; CARDNAMES: the file names of the card, one a line
#
# Reports, for each INF with a finding:
#   SRCDISKS   SourceDisksNames (or SourceDisksFiles) only for other processors
#   INSTALL    a section that exists only as .NTx86 (.NTia64, .NTamd64): what is to install is not defined
#   MISSING    files its own [SourceDisksFiles] names that the card does not have
#   COPY       files its CopyFiles sections copy (those not of another processor) that the card does not have
# and at the end the totals and every missing file with the INFs that name it.
use strict; use warnings;
my ($dir, $names, $v) = @ARGV;
my $ARCH = $ENV{XPINF_ARCH} || "arm";     # the processor of the card: the sections named .arm or .arm64
die "usage: xpinfaudit.pl INFDIR CARDNAMES [-v]\n" unless defined $names && -d $dir;
my %card; open(my $n, "<", $names) or die "xpinfaudit: $names: $!\n";
while (<$n>) { chomp; s/\r$//; $card{lc $_} = 1 if length }
sub oncard { my $f = lc shift; return 1 if $card{$f}; (my $c = $f) =~ s/.$/_/; return $card{$c} ? 1 : 0 }
my @other = qw(x86 ia64 amd64 alpha axp64 mips ppc);
my (%missing, %cmissing, $nsrc, $ninst, $nmiss, $ninf, $ncm);
opendir(my $d, $dir) or die;
for my $f (sort grep { /\.inf$/i } readdir $d) {
    open(my $h, "<:raw", "$dir/$f") or next; local $/; my $t = <$h>; close $h;
    if ($t =~ /^\xff\xfe/) { require Encode; $t = Encode::decode("UTF-16LE", substr($t, 2)) }
    $t =~ s/\r//g; $ninf++;
    my (%sec, $cur, %files);
    for my $l (split /\n/, $t) {
        if ($l =~ /^\s*\[([^\]]+)\]/) { $cur = lc $1; $cur =~ s/^\s+|\s+$//g; $sec{$cur} //= []; next }
        next unless defined $cur; next if $l =~ /^\s*(;|$)/;
        push @{ $sec{$cur} }, $l;
    }
    my @find;
    # the source disks
    for my $base ("sourcedisksnames", "sourcedisksfiles") {
        my @dec = grep { exists $sec{"$base.$_"} } @other;
        next unless @dec;
        next if exists $sec{$base} || exists $sec{"$base.$ARCH"};
        push @find, "SRCDISKS  [$base] only for " . join(", ", @dec); $nsrc++;
    }
    # sections that exist only for another processor
    my %only;
    for my $s (keys %sec) {
        next unless $s =~ /^(.*)\.nt(x86|ia64|amd64|alpha|axp64)(\..*)?$/;
        my ($b, $rest) = ($1, $3 // "");
        next if exists $sec{"$b.ntarm$rest"} || exists $sec{"$b.nt$rest"} || exists $sec{"$b$rest"};
        $only{"$b$rest"}{$2} = 1;
    }
    for my $b (sort keys %only) { push @find, "INSTALL   [$b] only as .NT" . join("/", sort keys %{ $only{$b} }); $ninst++ }
    # its files
    my @fs = exists $sec{"sourcedisksfiles.$ARCH"} || exists $sec{"sourcedisksfiles"}
           ? (@{ $sec{"sourcedisksfiles.$ARCH"} // [] }, @{ $sec{"sourcedisksfiles"} // [] })
           : map { @{ $sec{"sourcedisksfiles.$_"} // [] } } "x86";
    my @miss;
    for my $l (@fs) { next unless $l =~ /^\s*"?([^\s"=,;]+)"?\s*=/; my $x = $1; next if $x =~ /%/; next if $files{lc $x}++; push @miss, $x unless oncard($x) }
    if (@miss) { push @find, sprintf("MISSING   %d of %d files: %s", scalar @miss, scalar keys %files, join(" ", @miss[0 .. ($#miss > 11 && !$v ? 11 : $#miss)]) . ($#miss > 11 && !$v ? " ..." : "")); $nmiss += @miss; push @{ $missing{lc $_} }, $f for @miss }
    # what it copies: the file lists its CopyFiles lines name, from sections that are not of another processor
    my (%lists, @cmiss, %cseen);
    for my $s (keys %sec) {
        next if $s =~ /\.(nt)?(x86|ia64|amd64|alpha|axp64|mips|ppc)(\.|$)/;
        for my $l (@{ $sec{$s} }) {
            next unless $l =~ /^\s*copyfiles\s*=\s*(.*)$/i;
            for my $x (split /,/, $1) { $x =~ s/^\s+|\s+$|;.*$//g; next unless length $x; if ($x =~ /^\@(.+)/) { my $one = $1; push @cmiss, $one unless $cseen{lc $one}++ || oncard($one) } else { $lists{lc $x} = 1 } }
        }
    }
    my $ncopy = 0;
    for my $s (sort keys %lists) {
        for my $l (@{ $sec{$s} // [] }) {
            my @p = map { s/^\s+|\s+$//gr } split /,/, ($l =~ s/;.*$//r); next unless @p && length $p[0];
            my $src = (defined $p[1] && length $p[1]) ? $p[1] : $p[0]; $src =~ s/^"|"$//g; next if $src =~ /%/;
            next if $cseen{lc $src}++; $ncopy++;
            push @cmiss, $src unless oncard($src);
        }
    }
    $ncopy += grep { 1 } ();
    if (@cmiss) { push @find, sprintf("COPY      %d of %d files it copies are not on the card: %s", scalar @cmiss, scalar keys %cseen, join(" ", @cmiss[0 .. ($#cmiss > 11 && !$v ? 11 : $#cmiss)]) . ($#cmiss > 11 && !$v ? " ..." : "")); $ncm += @cmiss; push @{ $cmissing{lc $_} }, $f for @cmiss }
    next unless @find;
    print "$f\n"; print "    $_\n" for @find;
}
printf "\n%d INFs: %d without source disks for ARM, %d sections only for another processor, %d files named and not on the card (%d different)\n",
    $ninf // 0, $nsrc // 0, $ninst // 0, $nmiss // 0, scalar keys %missing;
printf "%d files that INFs copy are not on the card (%d different)\n", $ncm // 0, scalar keys %cmissing;
if ($v) { print "\n# files copied and not on the card\n"; printf "%-24s %s\n", $_, join(" ", @{ $cmissing{$_} }) for sort keys %cmissing }
if ($v) { print "\n# missing files\n"; printf "%-24s %s\n", $_, join(" ", @{ $missing{$_} }) for sort keys %missing }
