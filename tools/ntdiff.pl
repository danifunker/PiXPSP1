#!/usr/bin/perl
# The sources of the port that are NT's own with ARM changes are kept as edit scripts
# (FILE.ntdiff) over the NT tree (PRIVATE, PUBLIC), which this repository does not carry.
# An edit script names its NT sources on the first line, then copies their lines
# ("=SOURCE LINE COUNT", "=SOURCE LINE COUNT INDENT" moved by INDENT columns,
# "=SOURCE LINE COUNT INDENT TAGS" with TAGS in front: the "@x:" tags of the setup INFs,
# PRODFILT, after a negative INDENT cut the source's own) and adds the port's own ("+TEXT").
# A binary file (a bitmap, an icon) is its one source byte for byte ("#raw").
#
# After the first line an edit script names the SHA-256 of each source, as it is on disk ("#sha256 HEX", one
# line a source, in the order of the first line): the script was made over exactly those files. A source
# that is not there, or is another file than the script was made over, is said, by tree (Windows XP,
# Server 2003, Windows 2000, NT 4.0, Visual C++ 6.0, the ARC kit), and the file of the script is not written.
# The hashes of the sources are remembered with their size and time (NTROOT/.ntdiff-hashes, or the file
# NTDIFF_CACHE names), so a file is read for its hash once.
#
#   ntdiff.pl apply  NTROOT DIR|FILE.ntdiff...   write each FILE that is missing or older than its script
#   ntdiff.pl update NTROOT DIR|FILE.ntdiff...   rewrite each script from its FILE, over the same sources
#   ntdiff.pl make   NTROOT FILE SOURCE...       write FILE.ntdiff, SOURCE relative to NTROOT
#   ntdiff.pl verify NTROOT DIR|FILE.ntdiff...   check the sources of the scripts and say what is wrong, by tree
#   ntdiff.pl stamp  NTROOT DIR|FILE.ntdiff...   give each script that has none its "#sha256" lines
# apply and verify end with status 3 when a source is missing or not the one of its script.
use strict; use warnings;

my ($cmd, $root, @args) = @ARGV;
die "usage: ntdiff.pl apply|update|make|verify|stamp NTROOT ...\n" unless $cmd && $root && @args;

# The hashes of the sources: NAME (relative to NTROOT) -> hash, from the cache where the size and the time of
# the file are those it was read with, else read now: by Digest::SHA, or where perl has none (the container of
# the build) by sha256sum, every file that is wanted in one run of it.
my (%hash, %cache, $dirty);
my $cachefile = $ENV{NTDIFF_CACHE} // "$root/.ntdiff-hashes";
sub hashes {
    my @want = grep { !exists $hash{$_} } @_;
    return unless @want;
    if (!%cache && open(my $c, '<', $cachefile)) { while (<$c>) { chomp; my ($h, $z, $m, $n) = split /\t/, $_, 4; $cache{$n} = [$h, $z, $m] if defined $n; } close $c; $cache{''} = 1; }
    my @read;
    for my $n (@want) {
        my @st = stat("$root/$n");
        if (!@st || !-f _) { $hash{$n} = undef; next; }
        my $c = $cache{$n};
        if (ref $c && $c->[1] == $st[7] && $c->[2] == $st[9]) { $hash{$n} = $c->[0]; next; }
        push @read, [$n, $st[7], $st[9]];
    }
    return unless @read;
    my %got;
    if (eval { require Digest::SHA; 1 }) {
        $got{$_->[0]} = eval { Digest::SHA->new(256)->addfile("$root/$_->[0]", 'b')->hexdigest } for @read;
    } else {
        my $list = "$cachefile.$$.list";
        open(my $l, '>', $list) or die "ntdiff: $list: $!\n"; print $l "$root/$_->[0]\0" for @read; close $l;
        open(my $x, '-|', "xargs -0 sha256sum < '$list' 2> /dev/null") or die "ntdiff: sha256sum: $!\n";
        while (<$x>) { $got{substr($2, length($root) + 1)} = $1 if /^\\?([0-9a-f]{64}) [ *](.*)$/; }
        close $x; unlink $list;
    }
    for (@read) { my ($n, $z, $m) = @$_; $hash{$n} = $got{$n}; next unless defined $got{$n}; $cache{$n} = [$got{$n}, $z, $m]; $dirty = 1; }
}
sub savecache {
    return unless $dirty;
    my $t = "$cachefile.$$.tmp";
    open(my $c, '>', $t) or return;
    for (sort keys %cache) { next if $_ eq '' || !ref $cache{$_}; print $c join("\t", @{$cache{$_}}, $_), "\n"; }
    close $c; rename $t, $cachefile; $dirty = 0;
}
END { savecache(); }

# The first lines of a script: the names of its sources and, where it has them, their hashes.
sub header {
    my ($script) = @_;
    my @cmds = split /\n/, slurp($script), -1;
    pop @cmds if @cmds && $cmds[-1] eq '';
    my ($tag, @names) = split ' ', shift(@cmds) // '';
    die "ntdiff: $script: no #ntdiff line\n" unless defined $tag && $tag eq '#ntdiff';
    my @sums;
    push @sums, $1 while @cmds && $cmds[0] =~ /^#sha256 ([0-9a-f]{64})$/ && defined shift @cmds;
    return (\@names, \@sums, \@cmds);
}

# The tree of a source by the first part of its name, in the order they are reported.
my @TREES = (['nt', 'Windows XP SP1'], ['ws03', 'Windows Server 2003'], ['w2k', 'Windows 2000'], ['nt4', 'Windows NT 4.0'],
             ['vc6', 'Visual C++ 6.0 (MFC)'], ['arc', 'ARC kit (Digital)'], ['other', 'other']);
sub tree {
    my ($n) = @_;
    return 'nt4' if $n =~ m{^(private|public)/}i;
    return 'arc' if $n =~ m{^\.\./nt35/};
    return lc $1 if $n =~ m{^(nt|ws03|w2k|vc6)/}i;
    return 'other';
}

# What is wrong with the sources of a script: a list of [tree, source, what], empty when all is well.
my %seen;       # tree -> { ok, nohash, missing, wrong } counts, for verify
my @wrong;      # [tree, script, source, what]
sub check {
    my ($script, $names, $sums) = @_;
    hashes(@$names);
    my $bad = 0;
    for my $i (0 .. $#$names) {
        my ($n, $t) = ($names->[$i], tree($names->[$i]));
        my $what = !defined $hash{$n} ? 'missing' : !defined $sums->[$i] ? 'nohash' : $sums->[$i] ne $hash{$n} ? 'wrong' : 'ok';
        $seen{$t}{$what}++;
        next if $what eq 'ok' || $what eq 'nohash';
        push @wrong, [$t, $script, $n, $what eq 'missing' ? 'is not there' : "is not the file the script was made over (sha256 $hash{$n}, wanted $sums->[$i])"];
        $bad = 1;
    }
    return $bad;
}
sub report {
    my ($all) = @_;
    for my $t (@TREES) {
        my ($k, $name) = @$t; my $c = $seen{$k} or next;
        printf "%-22s %5d sources: %d right%s%s%s\n", $name, ($c->{ok} // 0) + ($c->{nohash} // 0) + ($c->{missing} // 0) + ($c->{wrong} // 0), $c->{ok} // 0,
            $c->{wrong} ? ", $c->{wrong} WRONG" : '', $c->{missing} ? ", $c->{missing} MISSING" : '', $c->{nohash} ? ", $c->{nohash} without a hash in the script" : '' if $all;
        print STDERR "ntdiff: $name: $_->[2] $_->[3] ($_->[1])\n" for grep { $_->[0] eq $k } @wrong;
    }
}

sub slurp { my $f = shift; open(my $h, '<:raw', $f) or die "ntdiff: $f: $!\n"; local $/; my $d = <$h>; return $d // ''; }
sub source { my $d = slurp("$root/$_[0]"); $d =~ s/[\r\x1a]//g; my @l = split /\n/, $d, -1; pop @l if @l && $l[-1] eq ''; return \@l; }
sub spill { my ($f, $d) = @_; my $t = "$f." . $$ . int(rand(1e9)); open(my $h, '>:raw', $t) or die "ntdiff: $f: $!\n"; print $h $d; close $h; rename $t, $f or die "ntdiff: $f: $!\n"; }
sub scripts {
    my @s;
    for my $a (@_) {
        if (!-d $a) { push @s, $a; next; }
        opendir(my $d, $a) or die "ntdiff: $a: $!\n";
        for (sort readdir $d) {
            next if /^\./ || $_ eq 'obj';
            push @s, -d "$a/$_" ? scripts("$a/$_") : /\.ntdiff$/ ? "$a/$_" : ();
        }
    }
    return @s;
}
sub indent { my ($l, $d) = @_; return $l if $l eq '' || $d == 0; return (' ' x $d) . $l if $d > 0; return length($l) >= -$d ? substr($l, -$d) : "\0"; }
# the INF tags a line starts with (PRODFILT: "@x:", one or more) and the rest of it
sub untag { my ($t) = $_[0] =~ /^((?:\@.:)*)/s; return ($t, substr($_[0], length $t)); }

sub generate {
    my ($script, $names, $cmds) = @_;
    my @names = @$names; my @cmds = @$cmds;
    my @src = map { source($_) } @names;
    my ($out, $eol) = ('', "\n");
    for (@cmds) {
        if (/^\+(.*)$/s) { $out .= $1 . $eol; next; }
        if (/^=(\d+) (\d+) (\d+)(?: (-?\d+)(?: (.+))?)?$/) { my ($d, $p) = ($4 // 0, $5 // ''); $out .= $p . indent($_, $d) . $eol for @{$src[$1 - 1]}[$2 - 1 .. $2 + $3 - 2]; next; }
        if ($_ eq '#raw') { $out .= slurp("$root/$names[0]"); next; }
        if ($_ eq '#crlf') { $eol = "\r\n"; next; }
        if ($_ eq '#noeol') { $out =~ s/\r?\n\z//; next; }
        die "ntdiff: $script: bad line: $_\n";
    }
    return ($out, @names);
}

sub diff {
    my ($file, @names) = @_;
    my $d = slurp($file);
    # (a binary file: its source as it is, else nothing an edit script can make)
    hashes(@names);
    my @sums = map { defined $hash{$_} ? "#sha256 $hash{$_}" : () } @names;
    if ($d =~ /\x00/) { die "ntdiff: $file: binary, not its source\n" unless @names == 1 && $d eq slurp("$root/$names[0]"); return join("\n", "#ntdiff @names", @sums, '#raw') . "\n"; }
    my $crlf = $d =~ /\r\n/;
    $d =~ s/\r\n/\n/g if $crlf;
    my $noeol = $d ne '' && $d !~ /\n\z/;
    my @t = split /\n/, $d, -1;
    pop @t if @t && $t[-1] eq '';
    my @src = map { source($_) } @names;
    my (%at, %body);
    for my $s (0 .. $#src) {
        for (0 .. $#{$src[$s]}) {
            (my $k = $src[$s][$_]) =~ s/^\s+//; push @{$at{$k}}, [$s, $_];
            my ($g, $b) = untag($src[$s][$_]); push @{$body{$b}}, [$s, $_, $g] if $b =~ /\S/;
        }
    }
    my @out = ("#ntdiff @names", @sums);
    push @out, '#crlf' if $crlf;
    my ($ps, $pe) = (-1, -1);
    for (my $i = 0; $i < @t;) {
        my ($bs, $bi, $bl, $bd) = (-1, -1, 0, 0);
        (my $k = $t[$i]) =~ s/^\s+//;
        for my $c (@{$at{$k} || []}) {
            my ($s, $j) = @$c;
            my $in = (length($t[$i]) - length($k)) - (length($src[$s][$j]) - length($k));
            my $l = 0;
            $l++ while $i + $l < @t && $j + $l < @{$src[$s]} && indent($src[$s][$j + $l], $in) eq $t[$i + $l];
            next if $l < $bl || $l == 0;
            next if $l == $bl && !($in == 0 && $bd != 0) && !($in == $bd && $s == $ps && $j == $pe);
            ($bs, $bi, $bl, $bd) = ($s, $j, $l, $in);
        }
        my $chars = 0;
        $chars += () = $t[$_] =~ /\S/g for $i .. $i + $bl - 1;
        if ($bl >= 3 || ($bl >= 1 && $chars >= 20)) {
            push @out, sprintf('=%d %d %d', $bs + 1, $bi + 1, $bl) . ($bd ? " $bd" : '');
            ($ps, $pe) = ($bs, $bi + $bl);
            $i += $bl;
            next;
        }
        # a line of a source under other INF tags: copied without them, the line's own in front
        # (the same source line again first, as a line copied for each CPU)
        my ($g, $b) = untag($t[$i]);
        my @c = grep { $_->[2] ne $g } @{$body{$b} || []};
        if (@c) {
            my ($c) = (grep({ $_->[0] == $ps && $_->[1] == $pe - 1 } @c), grep({ $_->[0] == $ps && $_->[1] == $pe } @c), @c);
            my ($s, $j, $cut) = ($c->[0], $c->[1], -length $c->[2]);
            my $l = 1;
            $l++ while $i + $l < @t && $j + $l < @{$src[$s]} && $g . indent($src[$s][$j + $l], $cut) eq $t[$i + $l];
            push @out, sprintf('=%d %d %d %d', $s + 1, $j + 1, $l, $cut) . ($g ne '' ? " $g" : '');
            ($ps, $pe) = ($s, $j + $l);
            $i += $l;
            next;
        }
        push @out, "+$t[$i]";
        $i++;
    }
    push @out, '#noeol' if $noeol;
    return join("\n", @out) . "\n";
}

if ($cmd eq 'make') {
    my ($file, @names) = @args;
    spill("$file.ntdiff", diff($file, @names));
    exit 0;
}

die "ntdiff: unknown command $cmd\n" unless $cmd =~ /^(apply|update|verify|stamp)$/;
my @scripts = scripts(@args);
# (the hashes of every source at once: one run of sha256sum where that is how they are read)
my %head; { my %all; for my $script (@scripts) { $head{$script} = [header($script)]; $all{$_} = 1 for @{$head{$script}[0]}; } hashes(sort keys %all); }

if ($cmd eq 'verify' || $cmd eq 'stamp') {
    for my $script (@scripts) {
        my ($names, $sums, $cmds) = @{$head{$script}};
        my $bad = check($script, $names, $sums);
        next unless $cmd eq 'stamp' && !$bad && !@$sums;
        spill($script, join("\n", "#ntdiff @$names", (map { "#sha256 $hash{$_}" } @$names), @$cmds) . "\n");
    }
    report(1);
    exit(@wrong ? 3 : 0);
}

for my $script (@scripts) {
    (my $file = $script) =~ s/\.ntdiff$//;
    my ($names, $sums, $cmds) = @{$head{$script}};
    # (a source that is missing or another file: said at the end, and the file of the script left alone)
    next if check($script, $names, $sums);
    my ($want, @names) = generate($script, $names, $cmds);
    if ($cmd eq 'update') {
        my $new = diff($file, @names);
        spill($script, $new) if $new ne slurp($script);
        next;
    }
    next if -e $file && slurp($file) eq $want;
    if (-e $file && -M $file < -M $script) {
        print STDERR "ntdiff: $file has changes its script does not (ntdiff.pl update)\n";
        next;
    }
    spill($file, $want);
}
report(0);
exit(@wrong ? 3 : 0);
