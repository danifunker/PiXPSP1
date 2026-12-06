#!/usr/bin/perl
# inf2reg.pl: the registry sections of a setup INF (HIVESYS.INF) as a .reg file for
# hivexregedit --merge, as text setup applies them to the SYSTEM hive (spconfig.c): the
# [DelReg] section first, then [AddReg] (the sections of one name are one section). The keys of
# HKLM,"SYSTEM\..." are written under HKEY_LOCAL_MACHINE\SYSTEM, CurrentControlSet as
# ControlSet001; %name% is replaced from [Strings].
#
# The flags of an AddReg line (setupapi.h): FLG_ADDREG_BINVALUETYPE 1, NOCLOBBER 2, DELVAL 4,
# APPEND 8, KEYONLY 0x10; type REG_SZ 0, REG_MULTI_SZ 0x10000, REG_EXPAND_SZ 0x20000, REG_DWORD
# 0x10001, REG_NONE 0x20001, and binary data of another type its number in the high word
# (0x80001 REG_RESOURCE_LIST). NOCLOBBER is not kept: the values are added to a new hive.
#
# Usage: perl tools/inf2reg.pl HIVESYS.INF > hivesys.reg
#        perl tools/inf2reg.pl -software HIVESFT.INF > hivesft.reg    the keys of HKLM,"SOFTWARE\..." and those of
#               HKCR (HIVECLS.INF), which are SOFTWARE\Classes, under HKEY_LOCAL_MACHINE\SOFTWARE
#        perl tools/inf2reg.pl -default HIVEDEF.INF > hivedef.reg     the keys of HKCU, under HKEY_USERS\.DEFAULT
use strict;
use warnings;

my $hive = 'SYSTEM'; if (@ARGV && $ARGV[0] =~ /^-(software|default)$/) { $hive = uc $1; shift }
my $inf = shift or die "usage: inf2reg.pl [-software|-default] FILE.INF\n";
open(my $fh, '<:raw', $inf) or die "inf2reg: $inf: $!\n";
my $text = do { local $/; <$fh> };
close $fh;
if ($text =~ /^\xFF\xFE/) {
    require Encode;
    $text = Encode::decode('UTF-16LE', substr($text, 2));
}
$text =~ s/\r//g;

# the lines of each section, continuations joined, comments dropped
my (%sect, $cur);
my $pending = '';
for my $line (split /\n/, $text) {
    $line = $pending . $line;
    $pending = '';
    $line = strip_comment($line);
    if ($line =~ /\\\s*$/) {
        $line =~ s/\\\s*$//;
        $pending = $line;
        next;
    }
    next if $line =~ /^\s*$/;
    if ($line =~ /^\s*\[([^\]]+)\]\s*$/) {
        $cur = lc $1;
        $sect{$cur} ||= [];
        next;
    }
    push @{$sect{$cur}}, $line if defined $cur;
}

my %str;
for my $l (@{$sect{strings} || []}) {
    next unless $l =~ /^\s*([^=]+?)\s*=\s*(.*?)\s*$/;
    my ($k, $v) = (lc $1, $2);
    $v = $1 if $v =~ /^"(.*)"$/;
    $v =~ s/""/"/g;
    $str{$k} = $v;
}

print "Windows Registry Editor Version 5.00\n\n";
print "; $inf: [DelReg] and [AddReg] (tools/inf2reg.pl)\n\n";

# the keys written (hivexregedit makes a key only under one that is there): each key's
# parents before it
my %made = ("hkey_local_machine\\system" => 1);
sub header {
    my ($key) = @_;
    my @p = split /\\/, $key;
    for my $i (2 .. $#p - 1) {
        my $a = join("\\", @p[0 .. $i]);
        next if $made{lc $a}++;
        print "[$a]\n\n";
    }
    $made{lc $key} = 1;
    print "[$key]\n";
}

for my $l (@{$sect{delreg} || []}) {
    my @f = fields($l);
    my $key = regkey($f[0], $f[1]) or next;
    if (@f < 3) {
        print "[-$key]\n\n";
        delete $made{lc $_} for grep { lc($_) eq lc($key) || index(lc($_), lc("$key\\")) == 0 } keys %made;
    } else {
        header($key);
        print regname($f[2]), "=-\n\n";
    }
}

for my $l (@{$sect{addreg} || []}) {
    local $SIG{__WARN__} = sub { warn "inf2reg: $l: $_[0]" };
    my @f = fields($l);
    my $key = regkey($f[0], $f[1]) or next;
    my $flags = (defined $f[3] && $f[3] ne '') ? oct_or_hex($f[3]) : 0;
    my @data = @f[4 .. $#f];
    @data = grep { $_ ne '' } @data if ($flags & 1) && ($flags & 0xFFFF0001) != 0x10001;
    # (binary data that is not bytes, as a stray continuation of the INF makes it, is not a value:
    # the line is left out, as setup's parser rejects it)
    next if ($flags & 1) && ($flags & 0xFFFF0001) != 0x10001 && grep { !/^[0-9A-Fa-f]{1,2}$/ } @data;
    header($key);
    if (($flags & 0x10) || @f < 3) {
        print "\n";
        next;
    }
    my $name = regname(defined $f[2] ? $f[2] : '');
    if ($flags & 4) {
        print "$name=-\n\n";
        next;
    }
    my $type = $flags & 0xFFFF0001;
    my $v;
    if ($type == 0x10001) {                         # REG_DWORD: a number, or its 4 bytes
        my $n;
        if (@data > 1) {
            $n = 0;
            $n |= (hex($data[$_]) & 0xFF) << (8 * $_) for 0 .. 3;
        } else {
            $n = (defined $data[0] && $data[0] ne '') ? oct_or_hex(expand($data[0])) : 0;
        }
        $v = sprintf("dword:%08x", $n & 0xFFFFFFFF);
    } elsif ($type == 0x20001) {                    # REG_NONE
        $v = "hex(0):" . join(',', map { sprintf "%02x", hex } @data);
    } elsif ($flags & 1) {                          # binary, of the type of the high word
        my $t = $flags >> 16;
        my $bytes = join(',', map { sprintf "%02x", hex } @data);
        $v = $t ? sprintf("hex(%x):%s", $t, $bytes) : "hex:$bytes";
    } elsif ($type == 0x10000) {                    # REG_MULTI_SZ
        my @s = map { expand($_) } @data;
        if ($flags & 8) {
            # (APPEND: to the strings a value has; a new hive has none but these)
        }
        $v = "hex(7):" . utf16(join("\0", @s) . "\0\0");
    } elsif ($type == 0x20000) {                    # REG_EXPAND_SZ
        $v = "hex(2):" . utf16(expand(defined $data[0] ? $data[0] : '') . "\0");
    } else {                                        # REG_SZ
        $v = '"' . regstr(expand(defined $data[0] ? $data[0] : '')) . '"';
    }
    print "$name=$v\n\n";
}

sub strip_comment {
    my ($l) = @_;
    my $q = 0;
    for my $i (0 .. length($l) - 1) {
        my $c = substr($l, $i, 1);
        $q = !$q if $c eq '"';
        return substr($l, 0, $i) if $c eq ';' && !$q;
    }
    return $l;
}

# the comma-separated fields of a line, unquoted ("" is ")
sub fields {
    my ($l) = @_;
    my @f;
    my ($cur, $q, $any) = ('', 0, 0);
    for (my $i = 0; $i < length($l); $i++) {
        my $c = substr($l, $i, 1);
        if ($q) {
            if ($c eq '"') {
                if ($i + 1 < length($l) && substr($l, $i + 1, 1) eq '"') { $cur .= '"'; $i++; next; }
                $q = 0;
            } else {
                $cur .= $c;
            }
        } elsif ($c eq '"') {
            $q = 1;
        } elsif ($c eq ',') {
            push @f, trim($cur);
            $cur = '';
        } else {
            $cur .= $c;
        }
    }
    push @f, trim($cur);
    return @f;
}

sub trim { my ($s) = @_; $s =~ s/^\s+|\s+$//g; return $s; }

sub expand {
    my ($s) = @_;
    $s =~ s/%([^%]*)%/$1 eq '' ? '%' : (exists $str{lc $1} ? $str{lc $1} : "%$1%")/ge;
    return $s;
}

sub regkey {
    my ($root, $path) = @_;
    if ($hive eq 'SOFTWARE') {
        return undef unless defined $root && defined $path;
        $path = expand($path);
        if (uc($root) eq 'HKCR') { $path = "SOFTWARE\\Classes" . ($path ne '' ? "\\$path" : '') }
        elsif (uc($root) ne 'HKLM') { return undef }
        return undef unless $path =~ s/^SOFTWARE(\\|$)//i;
        return "HKEY_LOCAL_MACHINE\\SOFTWARE" . ($path ne '' ? "\\$path" : '');
    }
    if ($hive eq 'DEFAULT') {
        return undef unless defined $root && uc($root) eq 'HKCU' && defined $path;
        $path = expand($path);
        return "HKEY_USERS\\.DEFAULT" . ($path ne '' ? "\\$path" : '');
    }
    return undef unless defined $root && uc($root) eq 'HKLM' && defined $path;
    $path = expand($path);
    return undef unless $path =~ s/^SYSTEM(\\|$)//i;
    $path =~ s/^CurrentControlSet(\\|$)/ControlSet001$1/i;
    return "HKEY_LOCAL_MACHINE\\SYSTEM" . ($path ne '' ? "\\$path" : '');
}

sub regname {
    my ($n) = @_;
    $n = expand($n);
    return $n eq '' ? '@' : '"' . regstr($n) . '"';
}

sub regstr { my ($s) = @_; $s =~ s/\\/\\\\/g; $s =~ s/"/\\"/g; return $s; }

sub utf16 {
    my ($s) = @_;
    return join(',', map { sprintf("%02x,%02x", ord($_) & 0xFF, ord($_) >> 8) } split //, $s);
}

sub oct_or_hex {
    my ($s) = @_;
    $s = trim($s);
    return hex($s) if $s =~ /^0x/i;
    return $s =~ /^\d+$/ ? $s + 0 : 0;
}
