        # (a relative path keeps its directories, as the cabinet stores them, with backslashes: the x86 files of
        # SysWOW64\wbem, build/make-wow64x86.sh; an absolute path is stored under its name alone)
        my $name = $f;
        if ($name =~ m{^/} || $name =~ m{(^|/)\.\.(/|$)}) { $name =~ s|.*/||; } else { $name =~ s{^(\./)+}{}; $name =~ s{/}{\\}g; }
#!/usr/bin/perl
# xpmkcab.pl OUT.cab FILE...      a cabinet of the files, compressed (MSZIP), one folder
# xpmkcab.pl -split BYTES PREFIX FILE...
#                                 cabinets PREFIX1.cab, PREFIX2.cab ... each of about BYTES at most
#                                 (each whole in itself: no file continues into the next)
#
# For what the port hands out in one piece and expands on the installed system with expand.exe
# ("expand -F:* OUT.cab DIRECTORY"): the x86 files of arm!32 (ARM32.md). tools/xpdrivercab.pl writes the
# driver cabinet of the setup source, stored.
#
# MSZIP: the data of the folder in blocks of 32768 bytes, each deflated by itself with the block before
# it as the dictionary, and "CK" in front. The checksums of the blocks are left zero ("not checked").
# A file is stored under its name (with the directories of a relative path), with the date of the file and the
# archive attribute.
use strict;
use Compress::Raw::Zlib;

sub mszip_blocks {          # the CFDATA blocks of one folder's data
    my ($data) = @_;
    my ($out, $n, $prev) = ('', 0, '');
    for (my $o = 0; $o < length($$data); $o += 32768) {
        my $chunk = substr($$data, $o, 32768);
        my %opt = (-WindowBits => -15, -Level => 9, -AppendOutput => 1);
        $opt{-Dictionary} = $prev if length $prev;
        my ($d, $st) = Compress::Raw::Zlib::Deflate->new(%opt);
        die "deflate: $st" unless $d;
        my $z = '';
        $d->deflate($chunk, $z) == Z_OK or die "deflate";
        $d->flush($z, Z_FINISH) == Z_OK or die "deflate flush";
        $z = "CK" . $z;
        $out .= pack('Vvv', 0, length($z), length($chunk)) . $z;     # checksum, compressed and plain size
        $prev = $chunk;
        $n++;
    }
    return ($out, $n);
}

sub dosdate {
    my @t = localtime($_[0]);
    return ((($t[5] - 80) << 9) | (($t[4] + 1) << 5) | $t[3], ($t[2] << 11) | ($t[1] << 5) | ($t[0] >> 1));
}

sub write_cab {
    my ($out, @files) = @_;
    my ($data, $cffile) = ('', '');
    for my $f (@files) {
        open my $h, '<:raw', $f or die "$f: $!";
        local $/;
        my $c = <$h>;
        # (a relative path keeps its directories, which the cabinet stores with backslashes: the x86 files of
        # SysWOW64\wbem, build/make-wow64x86.sh. An absolute path, or one with "..", is stored under its name alone.)
        my $name = $f;
        if ($name =~ m{^/} || $name =~ m{(^|/)\.\.(/|$)}) {
            $name =~ s|.*/||;
        } else {
            $name =~ s{^(\./)+}{};
            $name =~ s{/}{\\}g;
        }
        my ($date, $time) = dosdate((stat $f)[9]);
        $cffile .= pack('VVvvvv', length($c), length($data), 0, $date, $time, 0x20) . $name . "\0";
        $data .= $c;
    }
    my ($blocks, $n) = mszip_blocks(\$data);
    die "$out: too many blocks" if $n > 0xffff;
    my $coff_files = 36 + 8;
    my $coff_data = $coff_files + length($cffile);
    my $total = $coff_data + length($blocks);
    my $hdr = pack('a4VVVVVCCvvvvv', 'MSCF', 0, $total, 0, $coff_files, 0, 3, 1, 1, scalar(@files), 0, 0x1234, 0);
    my $folder = pack('Vvv', $coff_data, $n, 1);            # typeCompress 1: MSZIP
    open my $o, '>:raw', $out or die "$out: $!";
    print $o $hdr, $folder, $cffile, $blocks;
    close $o;
    printf "   wrote %s (%d files, %d bytes of %d)\n", $out, scalar(@files), $total, length($data);
    return $total;
}

if (@ARGV >= 3 && $ARGV[0] eq '-split') {
    my (undef, $limit, $prefix, @files) = @ARGV;
    # (a cabinet is closed when what went in so far would, by the ratio seen in the last one or by half as a
    #  first guess, go over the limit)
    my ($k, $ratio, $raw) = (1, 0.5, 0);
    my @cur;
    for my $f (@files) {
        my $s = -s $f;
        if (@cur && ($raw + $s) * $ratio > $limit) {
            my $t = write_cab("$prefix$k.cab", @cur);
            $ratio = $t / $raw * 1.03 if $raw;
            $k++; @cur = (); $raw = 0;
        }
        push @cur, $f; $raw += $s;
    }
    write_cab("$prefix$k.cab", @cur) if @cur;
} elsif (@ARGV >= 2) {
    my ($out, @files) = @ARGV;
    write_cab($out, @files);
} else {
    die "usage: xpmkcab.pl OUT.cab FILE...  |  xpmkcab.pl -split BYTES PREFIX FILE...\n";
}
