#!/usr/bin/perl
# The serial terminal of the machine from a script: what a headless system shows on its serial port
# (the console of the firmware and the loaders, the screens of text setup, a bug check, the SAC
# prompt), as text, and keys sent to it. For QEMU (-serial unix:PATH,server,nowait) and for a
# real board on a USB serial cable (/dev/ttyUSB0, 115200 8N1) alike.
#
#   serialterm.pl run PORT DIR          stay connected to PORT (a Unix socket, or a tty device):
#                                       all it sends is appended to DIR/serial.raw; what is written
#                                       to the pipe DIR/keys is sent to it. Run it in the background.
#   serialterm.pl screen DIR [ROWS COLS]  the screen now, 25 by 80: DIR/serial.raw through a VT100
#   serialterm.pl tail DIR [N]          the last N lines sent, as plain text (what scrolled by)
#   serialterm.pl key DIR KEY...        send keys: enter esc tab space bs up down left right home end
#                                       pgup pgdn ins del f1..f12, ctrl-X, or any other word as its text
#   serialterm.pl wait DIR TEXT [SECS]  wait until the screen shows TEXT (a regular expression), 60 s
#
# The keys are sent as the headless terminal of NT takes them (VT100: ESC [ A for an arrow, ESC 1 to
# ESC 0 for F1 to F10, ESC ! and ESC @ for F11 and F12), which the ARC console takes too.
use strict; use warnings;
use IO::Socket::UNIX; use IO::Select; use Fcntl; use POSIX ();

my $cmd = shift // "";
my %KEY = (enter => "\r", esc => "\e", tab => "\t", space => " ", bs => "\x08",
           up => "\e[A", down => "\e[B", right => "\e[C", left => "\e[D", home => "\e[H", end => "\e[K",
           pgup => "\e?", pgdn => "\e/", ins => "\e+", del => "\e-",
           f1 => "\e1", f2 => "\e2", f3 => "\e3", f4 => "\e4", f5 => "\e5", f6 => "\e6", f7 => "\e7",
           f8 => "\e8", f9 => "\e9", f10 => "\e0", f11 => "\e!", f12 => "\e\@");

sub render {    # the screen after all of DIR/serial.raw, and the lines that scrolled off it
    my ($dir, $rows, $cols) = @_;
    my $d = "";        # (nothing yet: the terminal has not started, or the machine has sent nothing)
    if (open(my $h, "<:raw", "$dir/serial.raw")) { local $/; $d = <$h> // ""; close $h; }
    my @s = map { [(" ") x $cols] } 1 .. $rows; my @gone; my ($r, $c) = (0, 0);
    my $scroll = sub { my $l = shift @s; my $t = join("", @$l); $t =~ s/\s+$//; push @gone, $t; push @s, [(" ") x $cols]; };
    my $clamp = sub { $r = 0 if $r < 0; $r = $rows - 1 if $r >= $rows; $c = 0 if $c < 0; $c = $cols - 1 if $c >= $cols; };
    $d =~ s/\x9b/\e[/g;                                   # the one-byte CSI of the ARC console
    # (VT-UTF8 where it is that; a byte that is not is of the PC character set the firmware and the
    # loaders draw with: its blocks and lines as the nearest of ASCII)
    $d =~ s{([\xc2-\xf4][\x80-\xbf]{1,3})|([\x80-\xff])}{
        if (defined $1) { my $u = $1; utf8::decode($u) ? $u : "?" }
        else { my $b = ord $2;
               $b == 0xdb ? "#" : $b == 0xdc ? "_" : $b == 0xdd || $b == 0xde || $b == 0xb3 || $b == 0xba ? "|" :
               $b == 0xc4 || $b == 0xcd ? "-" : $b >= 0xb0 && $b <= 0xb2 ? ":" : $b >= 0xb4 && $b <= 0xda ? "+" : "?" }
    }ge;
    pos($d) = 0;
    while (pos($d) < length $d) {
        if ($d =~ /\G\e\[([0-9;?]*)([A-Za-z@])/gc) {
            my @a = map { $_ eq "" ? 0 : $_ } split /;/, ($1 =~ s/\?//r), -1; my $k = $2; my $n = $a[0] || 1;
            if    ($k eq "H" || $k eq "f") { $r = ($a[0] || 1) - 1; $c = ($a[1] || 1) - 1; }
            elsif ($k eq "A") { $r -= $n } elsif ($k eq "B") { $r += $n }
            elsif ($k eq "C") { $c += $n } elsif ($k eq "D") { $c -= $n }
            elsif ($k eq "J") {
                my $m = $a[0] // 0;
                if ($m == 2) { @s = map { [(" ") x $cols] } 1 .. $rows }
                elsif ($m == 0) { $s[$r][$_] = " " for $c .. $cols - 1; for my $i ($r + 1 .. $rows - 1) { $s[$i] = [(" ") x $cols] } }
                else { $s[$r][$_] = " " for 0 .. $c; for my $i (0 .. $r - 1) { $s[$i] = [(" ") x $cols] } }
            }
            elsif ($k eq "K") {
                my $m = $a[0] // 0;
                my ($x, $y) = $m == 0 ? ($c, $cols - 1) : $m == 1 ? (0, $c) : (0, $cols - 1);
                $s[$r][$_] = " " for $x .. $y;
            }
            $clamp->();
        }
        elsif ($d =~ /\G\e[()][0-9A-B]/gc || $d =~ /\G\e[=>78DME]/gc) { }      # character sets, modes
        elsif ($d =~ /\G\e/gc) { }
        elsif ($d =~ /\G\r/gc) { $c = 0 }
        elsif ($d =~ /\G\n/gc) { if ($r == $rows - 1) { $scroll->() } else { $r++ } }
        elsif ($d =~ /\G\x08/gc) { $c-- if $c > 0 }
        elsif ($d =~ /\G\t/gc) { $c = ($c + 8) & ~7; $clamp->(); }
        elsif ($d =~ /\G[\x00-\x1f\x7f]/gc) { }
        elsif ($d =~ /\G(.)/gcs) {
            if ($c >= $cols) { $c = 0; if ($r == $rows - 1) { $scroll->() } else { $r++ } }
            $s[$r][$c++] = $1;
        }
    }
    return ([map { my $t = join("", @$_); $t =~ s/\s+$//; $t } @s], \@gone);
}

sub show { binmode(STDOUT, ":utf8"); my $s = shift; my $last = $#$s; $last-- while $last >= 0 && $s->[$last] eq ""; print "$_\n" for @$s[0 .. $last]; }

if ($cmd eq "run") {
    my ($port, $dir) = @ARGV; die "usage: serialterm.pl run PORT DIR\n" unless defined $dir;
    -d $dir or mkdir $dir or die "serialterm: $dir: $!\n";
    my $io;
    if (-S $port) {
        for (1 .. 50) { $io = IO::Socket::UNIX->new(Peer => $port) and last; select(undef, undef, undef, 0.2); }
        $io or die "serialterm: $port: $!\n";
    } else {
        system("stty", "-F", $port, "115200", "raw", "-echo", "cs8", "-cstopb", "-parenb", "-crtscts", "clocal") == 0 or die "serialterm: stty $port failed\n";
        sysopen($io, $port, O_RDWR | O_NOCTTY) or die "serialterm: $port: $!\n";
    }
    unlink "$dir/keys"; POSIX::mkfifo("$dir/keys", 0600) or die "serialterm: $dir/keys: $!\n";
    sysopen(my $keys, "$dir/keys", O_RDWR) or die "serialterm: $dir/keys: $!\n";      # (read and write: never at its end)
    open(my $raw, ">>:raw", "$dir/serial.raw") or die "serialterm: $dir/serial.raw: $!\n"; $raw->autoflush(1);
    my $sel = IO::Select->new($io, $keys);
    while (1) {
        for my $h ($sel->can_read) {
            my $n = sysread($h, my $buf, 4096);
            if ($h == $io) { exit 0 unless $n; print $raw $buf; }
            elsif ($n) {
                # (a key at a time: a terminal that is polled loses what comes faster)
                for my $b (split //, $buf) { syswrite($io, $b); select(undef, undef, undef, 0.004); }
            }
        }
    }
}
elsif ($cmd eq "screen") {
    my ($dir, $rows, $cols) = @ARGV; die "usage: serialterm.pl screen DIR [ROWS COLS]\n" unless defined $dir;
    my ($s) = render($dir, $rows || 25, $cols || 80); show($s);
}
elsif ($cmd eq "tail") {
    my ($dir, $n) = @ARGV; die "usage: serialterm.pl tail DIR [N]\n" unless defined $dir; $n ||= 40;
    my ($s, $gone) = render($dir, 25, 80);
    my @all = (@$gone, @$s); pop @all while @all && $all[-1] eq "";
    binmode(STDOUT, ":utf8"); my $from = @all > $n ? @all - $n : 0; print "$_\n" for @all[$from .. $#all];
}
elsif ($cmd eq "key") {
    my $dir = shift; die "usage: serialterm.pl key DIR KEY...\n" unless defined $dir && @ARGV;
    sysopen(my $k, "$dir/keys", O_WRONLY | O_NONBLOCK) or die "serialterm: $dir/keys: $! (is serialterm.pl run running?)\n";
    for my $w (@ARGV) {
        my $b = $KEY{lc $w} // ($w =~ /^ctrl-(.)$/i ? chr(ord(uc $1) & 0x1f) : $w);
        syswrite($k, $b); select(undef, undef, undef, 0.15);
    }
}
elsif ($cmd eq "wait") {
    my ($dir, $text, $secs) = @ARGV; die "usage: serialterm.pl wait DIR TEXT [SECS]\n" unless defined $text; $secs ||= 60;
    my $end = time + $secs;
    while (1) {
        my ($s, $gone) = render($dir, 25, 80);
        if (grep { /$text/ } @$s) { show($s); exit 0; }
        if (time >= $end) { show($s); print STDERR "serialterm: no \"$text\" after $secs s\n"; exit 1; }
        select(undef, undef, undef, 0.5);
    }
}
else { die "usage: serialterm.pl run|screen|tail|key|wait ...\n"; }
