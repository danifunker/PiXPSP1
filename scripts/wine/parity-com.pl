#!/usr/bin/perl
# parity-com.pl: step 2b of the Wine parity plan (WINE-PARITY.md): the COM classes and type libraries a module
# serves, as one hive (a SOFTWARE hive: Classes under it) registers them, compared with another's.
#   parity-com.pl [-w] REFHIVE PORTHIVE MODULE...
#     REFHIVE  a hive with Microsoft's module (an installed XP), PORTHIVE the port's (an installed card)
#     -w       read the reference's 32-bit view (Classes\Wow6432Node) instead of its 64-bit one
# For each module, by file name (the last part of the registered path, case ignored): each CLSID whose
# InprocServer32 or LocalServer32 names it, with its name, ProgID and ThreadingModel, and each type library
# whose win32 or win64 path names it. Then what the reference has and the port does not ("MISSING"), what the
# port has and the reference does not ("EXTRA"), and threading models that differ ("THREADING").
use strict; use warnings; use Win::Hivex;

my $wow = 0;
if (@ARGV && $ARGV[0] eq '-w') { $wow = 1; shift }
my ($refpath, $portpath, @mods) = @ARGV;
die "usage: parity-com.pl [-w] REFHIVE PORTHIVE MODULE...\n" unless $portpath && @mods;

sub child { my ($h, $n, $p) = @_; for my $c (split /\\/, $p) { $n = eval { $h->node_get_child($n, $c) } or return undef } $n }
sub sval { my ($h, $n, $name) = @_; my $v = eval { $h->node_get_value($n, $name) } or return undef;
    my $s = eval { $h->value_string($v) }; $s }
sub base { my $p = shift // ''; $p =~ s/^"//; $p =~ s/".*$//; $p =~ s/\s+\/.*$//; $p =~ s/.*[\\\/]//; lc $p }

# CLSID -> {file, name, progid, tm} and TypeLib GUID\ver -> file, for the modules asked
sub scan {
    my ($path, $classes) = @_;
    my $h = Win::Hivex->open($path);
    my $cls = child($h, $h->root, $classes) or die "$path: no $classes\n";
    my %want = map { lc($_) => 1 } @mods;
    my (%c, %t);
    if (my $cl = child($h, $cls, 'CLSID')) {
        for my $k ($h->node_children($cl)) {
            my $g = uc $h->node_name($k);
            for my $srv ('InprocServer32', 'LocalServer32') {
                my $s = child($h, $k, $srv) or next;
                my $f = base(sval($h, $s, ''));
                next unless $want{$f};
                my $pk = child($h, $k, 'ProgID');
                $c{$g} = { file => $f, srv => $srv, name => sval($h, $k, '') // '',
                           progid => ($pk ? sval($h, $pk, '') : undef) // '', tm => sval($h, $s, 'ThreadingModel') // '' };
                last;
            }
        }
    }
    if (my $tl = child($h, $cls, 'TypeLib')) {
        for my $g ($h->node_children($tl)) {
            for my $v ($h->node_children($g)) {
                for my $l ($h->node_children($v)) {
                    for my $plat ('win32', 'win64') {
                        my $p = child($h, $l, $plat) or next;
                        my $f = base(sval($h, $p, ''));
                        $t{uc($h->node_name($g)) . " " . $h->node_name($v)} = $f if $want{$f};
                    }
                }
            }
        }
    }
    return (\%c, \%t);
}

my ($rc, $rt) = scan($refpath, $wow ? 'Classes\\Wow6432Node' : 'Classes');
my ($pc, $pt) = scan($portpath, 'Classes');

for my $m (map { lc } @mods) {
    my @r = grep { $rc->{$_}{file} eq $m } keys %$rc;
    my @p = grep { $pc->{$_}{file} eq $m } keys %$pc;
    my %pp = map { $_ => 1 } @p; my %rr = map { $_ => 1 } @r;
    my @miss = sort grep { !$pp{$_} } @r; my @extra = sort grep { !$rr{$_} } @p;
    my @tm = sort grep { $pp{$_} && lc($rc->{$_}{tm}) ne lc($pc->{$_}{tm}) } @r;
    my @rtl = sort grep { $rt->{$_} eq $m } keys %$rt; my @ptl = sort grep { $pt->{$_} eq $m } keys %$pt;
    my %ptl = map { (split / /)[0] => 1 } @ptl;
    my @tlmiss = grep { !$ptl{(split / /)[0]} } @rtl;
    printf "%s\tclasses %d/%d, %d missing, %d extra, %d threading; type libraries %d/%d, %d missing\n",
        $m, scalar(@p), scalar(@r), scalar(@miss), scalar(@extra), scalar(@tm), scalar(@ptl), scalar(@rtl), scalar(@tlmiss);
    printf "    MISSING {%s} %s%s [%s %s]\n", $_, $rc->{$_}{name}, ($rc->{$_}{progid} ? " ($rc->{$_}{progid})" : ''), $rc->{$_}{srv}, $rc->{$_}{tm} for @miss;
    printf "    EXTRA {%s} %s%s\n", $_, $pc->{$_}{name}, ($pc->{$_}{progid} ? " ($pc->{$_}{progid})" : '') for @extra;
    printf "    THREADING {%s} %s: %s, port %s\n", $_, $rc->{$_}{name}, $rc->{$_}{tm} || '(none)', $pc->{$_}{tm} || '(none)' for @tm;
    printf "    TYPELIB MISSING {%s}\n", $_ for @tlmiss;
}
