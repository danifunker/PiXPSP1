#!/usr/bin/perl
# xpsetupfiles.pl TXTSETUP.SIF IMAGEDIR CDLIST [OUTDIR]: the files XP's text setup copies on a new
# install, as setupdd's spcopy.c makes its copy list: each line of [SourceDisksFiles] and
# [SourceDisksFiles.arm] whose copy option for a new install (its 10th field, INDEX_WINNTFILE) is
# set and not 3 (COPY_NEVER), into the directory its 8th field names in [WinntDirectories], under
# its 11th field's name if it has one. Each is found:
#   built   - an image the port builds (IMAGEDIR, obj/xp/image), whatever the case of its name;
#   cddata  - a data file of the XP SP1 CD (CDLIST: "path<TAB>size" lines of its ISO, I386\NAME or
#             the compressed I386\NAM_), which the setup card may carry: never its code;
#   code    - code (by its extension) the port has not built yet;
#   nodata  - a data file the CD lacks too.
# gui and guicode are the built and unbuilt images among the files text setup leaves to GUI setup
# (copy option 3 or none), which the INFs and components GUI setup installs copy.
# Writes OUTDIR/{built,cddata,code,nodata,gui,guicode}.txt ("name<TAB>targetdir<TAB>targetname<TAB>source")
# and prints the counts.
use strict; use warnings;
my ($sif, $imgdir, $cdlist, $out) = @ARGV;
die "usage: xpsetupfiles.pl TXTSETUP.SIF IMAGEDIR CDLIST [OUTDIR]\n" unless defined $cdlist;
$out //= ".";

# the file of a code module, which only a build makes
my $code = qr/\.(exe|dll|sys|drv|cpl|ocx|scr|com|acm|ax|tsp|ime|efi|mod|vxd|386|tlb|olb|rll|ds|ppd_?|cab|tsk|rom)$/i;

my (%sec, $cur);
open(my $f, "<", $sif) or die "$sif: $!\n";
while (<$f>) {
    s/\r?\n$//; s/^\s+//;
    next if $_ eq "" || /^;/;
    if (/^\[(.+)\]\s*$/) { $cur = lc $1; next }
    next unless defined $cur;
    push @{$sec{$cur}}, $_;
}
close $f;

# a line "key = f0,f1,..." (fields as setupdd splits them: by commas, outside quotes)
sub fields {
    my ($l) = @_;
    my ($k, $v) = $l =~ /^("[^"]*"|[^=]+?)\s*=\s*(.*)$/ or return;
    $k =~ s/^"|"$//g;
    $v =~ s/\s*;.*$// unless $v =~ /"/;
    my @f = map { my $x = $_; $x =~ s/^\s+|\s+$//g; $x =~ s/^"|"$//g; $x } split(/,/, $v, -1);
    return ($k, @f);
}

my %dirs;
for (@{$sec{"winntdirectories"} || []}) { my ($k, @f) = fields($_) or next; $dirs{$k} = $f[0] }

my %img;
opendir(my $d, $imgdir) or die "$imgdir: $!\n";
$img{lc $_} = "$imgdir/$_" for grep { -f "$imgdir/$_" } readdir $d;
closedir $d;

my %cd;
open(my $c, "<", $cdlist) or die "$cdlist: $!\n";
while (<$c>) { chomp; my ($p) = split /\t/; $cd{lc $p} = $p if $p =~ m{^I386/[^/]+$}i }
close $c;

my (%list, %seen);
for my $s ("sourcedisksfiles", "sourcedisksfiles.arm") {
    for (@{$sec{$s} || []}) {
        my ($name, @f) = fields($_) or next;
        my $opt = $f[9] // "";
        # (a file text setup never copies, copy option 3 or none: GUI setup copies it from the source if
        # an INF it installs names it, the fonts of font.inf, or the component it belongs to, sysoc.inf;
        # the images among them that the port builds, and those it does not yet)
        if (($opt eq "" || $opt == 3) && !$seen{"gui " . lc $name}++) {
            if (exists $img{lc $name}) { push @{$list{gui}}, join("\t", $name, "-", $name, $img{lc $name}) }
            elsif ($name =~ $code) { push @{$list{guicode}}, join("\t", $name, "-", $name, "-") }
            else {
                (my $z = lc $name) =~ s/.$/_/;
                my $p = $cd{"i386/" . lc $name} // $cd{"i386/$z"};
                push @{$list{guidata}}, join("\t", $name, "-", $name, $p) if defined $p;
            }
        }
        next if $opt eq "" || $opt == 3;
        next if $seen{lc $name}++;
        my $dir = defined $f[7] && exists $dirs{$f[7]} ? $dirs{$f[7]} : "?$f[7]";
        my $tgt = (defined $f[10] && $f[10] ne "") ? $f[10] : $name;
        my ($kind, $src);
        if (exists $img{lc $name}) { ($kind, $src) = ("built", $img{lc $name}) }
        elsif ($name =~ $code) { ($kind, $src) = ("code", "") }
        else {
            (my $z = lc $name) =~ s/.$/_/;
            if (exists $cd{"i386/" . lc $name}) { ($kind, $src) = ("cddata", $cd{"i386/" . lc $name}) }
            elsif (exists $cd{"i386/$z"}) { ($kind, $src) = ("cddata", $cd{"i386/$z"}) }
            else { ($kind, $src) = ("nodata", "") }
        }
        push @{$list{$kind}}, join("\t", $name, $dir, $tgt, $src);
    }
}
for my $k (qw(built cddata code nodata gui guicode guidata)) {
    open(my $o, ">", "$out/$k.txt") or die "$out/$k.txt: $!\n";
    print $o "$_\n" for sort @{$list{$k} || []};
    close $o;
    printf "%-7s %5d\n", $k, scalar @{$list{$k} || []};
}
