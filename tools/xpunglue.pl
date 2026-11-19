# unglue(TEXT): a space after a string literal that an identifier follows at once ("a"MACRO"b"),
# which C++ since 2011 reads as a literal with a suffix; comments and character literals are
# stepped over. For the edit scripts of the port: bash scratch/port.sh PATH 'require "tools/xpunglue.pl"; $_ = unglue($_)'
sub unglue {
    my $s = shift; my $o = '';
    while ($s =~ m{\G(?:(//[^\n]*)|(/\*.*?\*/)|('(?:\\.|[^'\\\n])*')|("(?:\\.|[^"\\\n])*")|(.))}gcs) {
        if (defined $4) { $o .= $4; $o .= ' ' if $s =~ /\G(?=[A-Za-z_])/gc }
        else { $o .= $1 // $2 // $3 // $5 }
    }
    $o;
}
1;
