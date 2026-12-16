#!/usr/bin/perl
# srcaudit.pl: which files of this repository are text of the source trees it is built over (the Windows XP,
# Server 2003, Windows 2000 and NT 4.0 trees, the MFC source of Visual C++ 6.0, the ARC kit), which the
# repository is to carry as edit scripts only (tools/ntdiff.pl), never as files.
#
#   srcaudit.pl scan  NTROOT              read every file of the trees once: its SHA-256 as it is and with the
#                                         line ends taken off, kept with its size and time in NTROOT/.srcscan
#                                         (or the file SRCSCAN names); a later scan reads only what changed
#   srcaudit.pl audit NTROOT [FILE...]    the tracked files of the repository (git ls-files, or FILEs) against
#                                         the scan, by tree:
#                                           SAME   the file is a file of a tree (as it is, or but for line ends)
#                                           NEAR   a file of a tree of the same name has most of its lines
#                                           MARK   it says "Copyright ... Microsoft" (or Digital) and is neither
#
# NTROOT has the trees under the names the edit scripts use: nt, ws03, w2k, private, public, vc6, and ../nt35.
use strict; use warnings;
use Digest::SHA;
use File::Find;

my ($cmd, $root, @args) = @ARGV;
die "usage: srcaudit.pl scan|audit NTROOT [FILE...]\n" unless $cmd && $root && $cmd =~ /^(scan|audit)$/;
my $scanfile = $ENV{SRCSCAN} // "$root/.srcscan";
my @TREES = (['nt', 'Windows XP SP1'], ['ws03', 'Windows Server 2003'], ['w2k', 'Windows 2000'], ['private', 'Windows NT 4.0'],
             ['public', 'Windows NT 4.0'], ['vc6', 'Visual C++ 6.0 (MFC)'], ['../nt35/arc', 'ARC kit (Digital)']);
# (what is text: the others are compared as they are only)
my $TEXT = qr/\.(c|h|cpp|cxx|hxx|hpp|inl|asm|s|inc|rc|rc2|def|src|idl|mc|w|x|inf|inx|txt|cmd|bat|mk|mak|tpl|tab|stb|pl|y|l|dlg|ver|manifest|man|xml|htm|html|js|vbs|css|reg|sif|ini|odl|acf|mof|sed|awk)$|(^|\/)(sources|makefile|dirs|makefil0)[^\/]*$/i;

sub slurp { my $f = shift; open(my $h, '<:raw', $f) or return undef; local $/; my $d = <$h>; return $d // ''; }
sub norm { my $d = shift; $d =~ s/[\r\x1a]//g; $d =~ s/[ \t]+\n/\n/g; return $d; }

# the scan: path -> [raw, norm, size, time]
my %scan;
if (open(my $c, '<', $scanfile)) { while (<$c>) { chomp; my ($r, $n, $z, $m, $p) = split /\t/, $_, 5; $scan{$p} = [$r, $n, $z, $m] if defined $p; } close $c; }

if ($cmd eq 'scan') {
    my ($read, $kept, %there) = (0, 0);
    for my $t (@TREES) {
        my $top = "$root/$t->[0]";
        next unless -d $top;
        my $n = 0;
        find({ follow_fast => 1, follow_skip => 2, no_chdir => 1, wanted => sub {
            return unless -f $_;
            my @st = stat(_); my $p = substr($_, length($root) + 1);
            $there{$p} = 1; $n++;
            my $c = $scan{$p};
            if ($c && $c->[2] == $st[7] && $c->[3] == $st[9]) { $kept++; return; }
            my $d = slurp($_); return unless defined $d;
            my $raw = Digest::SHA::sha256_hex($d);
            my $nrm = ($p =~ $TEXT && $d !~ /\x00/) ? Digest::SHA::sha256_hex(norm($d)) : '-';
            $scan{$p} = [$raw, $nrm, $st[7], $st[9]]; $read++;
        } }, $top);
        printf "%-22s %-12s %7d files\n", $t->[1], $t->[0], $n;
    }
    delete $scan{$_} for grep { !$there{$_} } keys %scan;
    open(my $c, '>', "$scanfile.tmp") or die "srcaudit: $scanfile: $!\n";
    print $c join("\t", @{$scan{$_}}, $_), "\n" for sort keys %scan;
    close $c; rename "$scanfile.tmp", $scanfile or die "srcaudit: $scanfile: $!\n";
    print "read $read, unchanged $kept; ", scalar(keys %scan), " files in $scanfile\n";
    exit 0;
}

die "srcaudit: no scan ($scanfile): run \"srcaudit.pl scan $root\" first\n" unless %scan;
my (%byraw, %bynorm, %byname);
for my $p (keys %scan) {
    push @{$byraw{$scan{$p}[0]}}, $p;
    push @{$bynorm{$scan{$p}[1]}}, $p if $scan{$p}[1] ne '-';
    my ($b) = $p =~ m{([^/]+)$}; push @{$byname{lc $b}}, $p;
}
sub treeof { my $p = shift; for my $t (@TREES) { return $t->[1] if index($p, "$t->[0]/") == 0; } return 'other'; }
my @files = @args ? @args : grep { !/\.ntdiff$/ } split /\0/, `git ls-files -z`;
my (%out, %count);
for my $f (@files) {
    next unless -f $f && !-l $f;
    my $d = slurp($f); next unless defined $d && length $d;
    my $raw = Digest::SHA::sha256_hex($d);
    my $text = $d !~ /\x00/;
    my $hit = $byraw{$raw} || ($text && length($d) > 200 ? $bynorm{Digest::SHA::sha256_hex(norm($d))} : undef);
    if ($hit) {
        my ($p) = sort @$hit;
        push @{$out{treeof($p)}}, sprintf("SAME  %-60s = %s%s", $f, $p, @$hit > 1 ? sprintf(" (and %d more)", @$hit - 1) : '');
        $count{SAME}++; next;
    }
    next unless $text;
    # a file of a tree of the same name with most of the lines of this one
    my ($b) = $f =~ m{([^/]+)$};
    my @mine = grep { /\S/ && length($_) > 12 } map { s/^\s+|\s+$//gr } split /\n/, norm($d);
    my ($best, $bestp) = (0, '');
    if (@mine >= 8) {
        for my $p (@{$byname{lc $b} || []}) {
            my $s = slurp("$root/$p"); next unless defined $s && $s !~ /\x00/;
            my %has; $has{$_} = 1 for map { s/^\s+|\s+$//gr } split /\n/, norm($s);
            my $n = grep { $has{$_} } @mine;
            ($best, $bestp) = ($n / @mine, $p) if $n / @mine > $best;
        }
    }
    if ($best >= 0.5) {
        push @{$out{treeof($bestp)}}, sprintf("NEAR  %-60s %3d%% of its lines are in %s", $f, 100 * $best, $bestp);
        $count{NEAR}++; next;
    }
    if ($d =~ /Copyright[^\n]{0,40}(Microsoft|Digital Equipment)/i) {
        push @{$out{'no tree file found'}}, sprintf("MARK  %-60s names %s in a copyright line", $f, $1);
        $count{MARK}++;
    }
}
for my $name ((map { $_->[1] } @TREES), 'other', 'no tree file found') {
    my $l = delete $out{$name} or next;
    print "\n$name\n"; print "  $_\n" for sort @$l;
}
printf "\n%d files checked: %d the same as a file of a tree, %d near one, %d with a copyright line and no tree file\n",
    scalar(@files), $count{SAME} // 0, $count{NEAR} // 0, $count{MARK} // 0;
exit((($count{SAME} // 0) + ($count{NEAR} // 0)) ? 3 : 0);
