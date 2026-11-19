# addtypename(TEXT): "typename" before the dependent types of a template that the C++ library headers of
# XP (public\sdk\inc\crt, the Dinkumware library of Visual C++ 6) name without it, as the compiler of
# their day allowed: _A::size_type, allocator<_Ty>::pointer, where _A and _Ty are template parameters of
# the file. A name followed by "(" (a call, _Tr::eof()) is left alone, and so is a base class.
# For the edit scripts of the port: bash scratch/port.sh PATH 'require "./tools/xptypename.pl"; $_ = addtypename($_)'
sub addtypename {
    my $s = shift;
    my %p; $p{$1} = 1 while $s =~ /\b(?:class|typename)\s+(_[A-Z]\w*)\s*(?=[,>=])/g;
    return $s unless %p;
    # (and the names the file gives, by a typedef, to a type made of one: _Imp of map, a _Tree of its parameters)
    for (1 .. 4) {
        my $n = join "|", map { quotemeta } keys %p;
        $p{$1} = 1 while $s =~ /\btypedef\s+[^;{}]*\b(?:$n)\b[^;{}]*[\s>*&](_[A-Z]\w*)\s*;/g;
    }
    my $names = join '|', map { quotemeta } sort { length $b <=> length $a } keys %p;
    my $after = qr/(?=\s*(?:[&*>,]|[A-Za-z_]))/;
    my $out = '';
    for my $line (split /(?<=\n)/, $s) {
        if ($line !~ /^\s*#/) {
            # a parameter's own member type: _A::size_type
            $line =~ s/(?<![\w:>])(?<!typename )(?<!public )(?<!protected )(?<!private )((?:$names)::[A-Za-z_]\w*)$after/typename $1/g;
            # a member type of a template of the parameter: allocator<_Ty>::pointer
            $line =~ s/(?<![\w:])(?<!typename )(?<!public )(?<!protected )(?<!private )(\b[A-Za-z_]\w*<[^<>;(){}]*\b(?:$names)\b[^<>;(){}]*>::[A-Za-z_]\w*)$after/typename $1/g;
        }
        $out .= $line;
    }
    $out;
}
1;
