#!/usr/bin/perl
# vread.pl MONSOCK DIRBASE VA NWORDS [VA NWORDS ...]: words of a process's user memory, read from the physical
# memory of QEMU by the memory manager's own (MIPS format) page tables. DIRBASE = KPROCESS.DirectoryTableBase[0].
use strict; use IO::Socket::UNIX;
my ($sock, $dirbase, @req) = @ARGV;
my $s = IO::Socket::UNIX->new(Peer => $sock) or die "monitor: $!";
sub rdprompt { my $b = ''; while ($b !~ /\(qemu\) $/) { my $r; sysread($s, $r, 65536) or last; $b .= $r } $b }
rdprompt();
sub xp { my ($pa, $n) = @_; print $s sprintf("xp /%dxw 0x%x\n", $n, $pa); my $t = rdprompt(); my @w;
  for (split /\n/, $t) { s/\r//g; next unless /^[0-9a-f]{8,16}: (.*)/; push @w, map { hex } split ' ', $1 } @w }
my $pd = (hex($dirbase) >> 6) << 12;
sub v2p { my $va = shift; my ($pde) = xp($pd + 4 * ($va >> 22), 1); return (undef, sprintf("pde %08x", $pde)) unless $pde & 2;
  my ($pte) = xp(((($pde >> 6) & 0xffffff) << 12) + 4 * (($va >> 12) & 0x3ff), 1); return (($pte >> 9) << 12) + ($va & 0xfff) if !($pte & 2) && !($pte & 4) && ($pte & 0x100);   # transition: the page is still in memory
  return (undef, sprintf("pte %08x", $pte)) unless $pte & 2;
  ((($pte >> 6) & 0xffffff) << 12) + ($va & 0xfff) }
while (@req) { my $va = hex(shift @req); my $n = shift @req; my @out;
  while ($n > 0) { my $k = (0x1000 - ($va & 0xfff)) / 4; $k = $n if $k > $n; my ($pa, $why) = v2p($va);
    if (defined $pa) { push @out, map { sprintf "%08x", $_ } xp($pa, $k) } else { push @out, "[$why]" x 1 }
    $va += 4 * $k; $n -= $k }
  print join(' ', @out), "\n" }
