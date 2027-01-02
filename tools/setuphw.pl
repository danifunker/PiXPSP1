#!/usr/bin/perl
# setuphw.pl PLATFORM DIR [INFROOT [IMAGES]]: the hardware of a platform put into the setup lists of DIR (layout.inf, txtsetup.sif,
# hivesys.inf, hivesft.inf ...; build/make-xptxtsetup.sh calls it in the container). What a platform has is said by
# build/setup/PLATFORM.txt and the groups it includes; the lists of the tree and their patches name no board.
#
#   include NAME                       the lines of build/setup/NAME.txt here
#   inf PATTERN...                     INFs of INFROOT (drivers/inf) copied into DIR
#   [FILE... : SECTION] PLACE          the lines that follow go into the section, in every FILE named:
#       top                            before its first line
#       end                            after its last line (of the last section of the name: what comes last in a
#                                      hive INF wins)
#       after KEY                      after the line of KEY (its first one); KEY is what stands before the =
#       keep                           the lines are keys: every other entry of the section goes
#       drop                           the lines are keys: these entries go
#       set                            the lines are entries: each takes the place of the one of its key
#       new SECTION2                   a section of its own, put before SECTION2
# Lines that begin with ; and empty ones are notes. %cpu% is the platform's name.
# Everything named must be there: a section, a key or an INF that is not found stops the build, and, with IMAGES (the
# directory of the built images), so does a program or driver put into [SourceDisksFiles.*] that is not built.
use strict;
use warnings;

my ($plat, $dir, $infroot, $images) = @ARGV;
die "usage: setuphw.pl PLATFORM DIR [INFROOT [IMAGES]]\n" unless defined $dir;
(my $here = $0) =~ s{[^/]*$}{}; my $src = "${here}../build/setup";
$infroot = "${here}../drivers/inf" unless defined $infroot;
my (%text, $n, %seen, %built);
sub bad { die "setuphw: $plat: @_\n" }
sub text { my $f = shift; $text{$f} //= do { open(my $h, '<:raw', "$dir/$f") or bad("$f: $!"); local $/; my $t = <$h>; \$t } }
sub key { my $l = shift; return $l =~ /^\s*([^=]+?)\s*=/ ? lc $1 : do { (my $k = lc $l) =~ s/^\s+|\s+$//g; $k } }

sub put {
    my ($where, $f, $section, $place, $arg, @l) = @_;
    my $t = text($f); my $in = join('', map { "$_\r\n" } @l); $n += @l;
    # (the loaders are made with the firmware, not among the images)
    if ($section =~ /^SourceDisksFiles\./i && $place eq 'end') { for (map { key($_) } @l) { $built{$_} = 1 if /\.(sys|dll|exe)$/ && !/^osloader/ } }
    if ($place eq 'new') {
        $$t =~ /^\[\Q$section\E\]/mi and bad("$where: $f has a [$section] already");
        $$t =~ s/^(?=\[\Q$arg\E\])/[$section]\r\n$in\r\n/mi or bad("$where: no [$arg] in $f");
        return;
    }
    # (the bounds of the section: the last one of the name for "end", else the first)
    my ($b, $e);
    while ($$t =~ /^\[\Q$section\E\][^\n]*\n/gmi) { $b = $+[0]; last if $place ne 'end' }
    defined $b or bad("$where: no [$section] in $f");
    pos($$t) = $b; $e = $$t =~ /^\[/gm ? $-[0] : length $$t;
    my $body = substr($$t, $b, $e - $b);
    if ($place eq 'top') { $body = $in . $body }
    elsif ($place eq 'end') { $body =~ s/((?:^[ \t]*(?:;[^\n]*)?\r?\n)*)\z/$in$1/m }
    elsif ($place eq 'after') {
        my $done = 0; my $k = lc $arg;
        $body = join('', map { my $r = $_; if (!$done && !/^\s*;/ && key($_) eq $k) { $done = 1; $r .= "\r\n" unless $r =~ /\n\z/; $r .= $in } $r } split(/(?<=\n)/, $body));
        $done or bad("$where: no $arg in [$section] of $f");
    } elsif ($place eq 'keep' || $place eq 'drop') {
        my %k = map { lc $_ => 0 } @l;
        $body = join('', grep { my $r = /^\s*(?:;|\r?$)/; unless ($r) { my $k = key($_); my $h = exists $k{$k}; $k{$k}++ if $h; $r = $place eq 'keep' ? $h : !$h } $r } split(/(?<=\n)/, $body));
        for (sort keys %k) { $k{$_} or bad("$where: no $_ in [$section] of $f") }
    } elsif ($place eq 'set') {
        for my $l (@l) { my $k = key($l); my $d = 0; $body = join('', map { !$d && !/^\s*;/ && key($_) eq $k ? do { $d = 1; "$l\r\n" } : $_ } split(/(?<=\n)/, $body)); $d or bad("$where: no $k in [$section] of $f") }
    } else { bad("$where: what is \"$place\"?") }
    substr($$t, $b, $e - $b) = $body;
}

sub group {
    my $name = shift; $seen{$name}++ and bad("$name.txt is included twice");
    open(my $h, '<', "$src/$name.txt") or bad("no build/setup/$name.txt");
    my ($head, @l); my $flush = sub { if ($head) { my ($w, $fs, @a) = @$head; @l or bad("$w: no lines"); put($w, $_, @a, @l) for split ' ', $fs } $head = undef; @l = () };
    while (my $l = <$h>) {
        $l =~ s/\s+\z//; $l =~ s/%cpu%/$plat/g; my $w = "$name.txt:$.";
        next if $l =~ /^\s*(?:;|$)/;
        if ($l =~ /^\[([^:\]]+?)\s*:\s*([^\]]+)\]\s*(\w+)\s*(.*)$/) { $flush->(); $head = [$w, $1, $2, $3, $4]; next }
        if ($l =~ /^include\s+(\w+)$/) { $flush->(); group($1); next }
        if ($l =~ /^inf\s+(.+)$/) {
            $flush->();
            for my $p (split ' ', $1) { my @f = glob("$infroot/$p"); @f && -f $f[0] or bad("$w: no $p in drivers/inf");
                for my $f (@f) { (my $b = $f) =~ s{.*/}{}; open(my $i, '<:raw', $f) or bad("$f: $!"); local $/; my $x = <$i>; open(my $o, '>:raw', "$dir/$b") or bad("$dir/$b: $!"); print $o $x; close $o or bad("$dir/$b: $!") } }
            next;
        }
        $head or bad("$w: a line of no section: $l");
        push @l, $l;
    }
    $flush->();
}
group($plat);
if (defined $images) {
    opendir(my $d, $images) or bad("$images: $!"); my %have = map { lc $_ => 1 } readdir $d;
    my @no = grep { !$have{$_} } sort keys %built;
    @no and bad("in the setup lists (build/setup) and not built: @no");
}
for my $f (sort keys %text) { open(my $h, '>:raw', "$dir/$f") or bad("$f: $!"); print $h ${$text{$f}}; close $h or bad("$f: $!") }
print "   setup lists: the hardware of $plat (" . join(', ', grep { $_ ne $plat } sort keys %seen) . "), $n lines\n";
