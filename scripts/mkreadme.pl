#!/usr/bin/perl
# mkreadme.pl: write README.md of every folder under scripts/ from MANIFEST.tsv: a table of its scripts, what
# each does and why it was written. Run from anywhere after changing the manifest.
use strict; use warnings; use File::Basename;
my $dir = dirname(__FILE__);
my %intro = (
    'build' => "Building the port: the patch cycle, one component or a list of them, the kernel, and the lists that say what to build next. All of them work on a build mirror (`work64/` for ARM64, `work/` for 32-bit ARM, `work86/` for the x86 side of WOW64) made by `build/` at the top of the repository.",
    'build/porting' => "Aids for moving source to another architecture: they read a build log and show or fix one class of error across many files.",
    'runtime' => "Working with a guest or its disk image whatever machine it runs on: typing into it, reading its logs and registry offline, reproducing a reported fault.",
    'debug' => "Looking inside a stopped or running guest with gdb through the emulator: naming addresses, reading stacks, tracing calls. The kernel runs relocated, so most of these start by working out its displacement. Python files are gdb scripts (`gdb -x`).",
    'drivers' => "Device and driver bring-up: the device tree, failing I/O requests, object names, a repeatable test run.",
    'hardware/pi4' => "The Raspberry Pi 4 rig: QEMU's `raspi4b` machine started by `tools/pi4/run.sh` with a card image in `\$PIXP_BUILD/tmp/pi4/sd.img`. These drive it.",
    'hardware/arm64' => "The generic ARM64 virtual machine (QEMU `virt` with UEFI): the kernel test of `tools/a64krn` and the text setup test of `tools/a64txt`. These keep it running and drive it.",
    'hardware/arm32' => "The 32-bit ARM port in QEMU: a kit of scripts around numbered slots (`VM=1` to `4`), each slot one emulated machine with its own disk, monitor and logs. `env.sh` names a slot's files; every other script here sources it.",
    'hardware/x86' => "A reference x86 Windows XP machine, to compare behaviour with Microsoft's own binaries.",
);
my (%rows, @order);
open my $m, '<', "$dir/MANIFEST.tsv" or die "MANIFEST.tsv: $!\n";
while (<$m>) {
    chomp; next if /^#/ || !/\S/;
    my ($src, $dst, $what, $why) = split /\|/, $_, 4;
    die "bad line: $_\n" unless defined $why;
    -f "$dir/$dst" or warn "mkreadme: no $dst\n";
    my ($d, $f) = $dst =~ m{^(.*)/([^/]+)$};
    push @order, $d unless $rows{$d};
    push @{$rows{$d}}, [$f, $what, $why, $src];
}
for my $d (@order) {
    open my $o, '>', "$dir/$d/README.md" or die "$d/README.md: $!\n";
    print $o "# scripts/$d\n\n", ($intro{$d} // ''), "\n\n";
    print $o "Every shell script sources `scripts/common.sh` for its paths (`\$PIXP_BUILD`, `\$PIXP_LOGS`, ...) and names its\nusage in its first comment lines.\n\n";
    print $o "| Script | What it does | Why it was written |\n|---|---|---|\n";
    print $o "| `$_->[0]` | $_->[1] | $_->[2] |\n" for sort { $a->[0] cmp $b->[0] } @{$rows{$d}};
    my @sub = grep { m{^\Q$d\E/[^/]+$} } @order;
    print $o "\nSee also: ", join(', ', map { "[`$_`](" . (split m{/}, $_)[-1] . "/README.md)" } @sub), ".\n" if @sub;
    close $o;
    printf "%-16s %d scripts\n", $d, scalar @{$rows{$d}};
}
