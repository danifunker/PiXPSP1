#!/usr/bin/perl
# xptxt64.pl TXTSETUP.SIF LAYOUT.INF: what the setup information of the ARM64 port has besides that of the
# 32-bit port (build/make-xptxtsetup.sh, for the ARM64 mirror): the drivers of a machine with a PCI bus and
# UEFI (QEMU's virt), which text setup loads beside those of the Raspberry Pi. One setup medium starts on
# every machine of the port; the setup loader loads what the lists name and each driver finds its device
# or none.
#   [BootBusExtenders.Load]     the PCI bus driver
#   [HardwareIdsDatabase]       the class of an NVM Express controller
#   [SCSI.Load], [SCSI]         the LSI 53C810 (symc810.sys) and an NVM Express controller (pixpnvme.sys), and of the adapters XP lists only those the
#                               port has a driver and a machine for: the setup loader of ARM64 loads the
#                               whole list (it has no detection of adapters, boot\setup\arm64\arm64dtect.c)
#   [InputDevicesSupport.Load]  the USB host controllers of a PCI bus, the hub and the HID class driver
#   [Keyboard.Load]             the keyboard of the HID class
#   [Display.Load], [Display]   the frame buffer of the UEFI firmware (efifb.sys), with its file list
#   [Map.Mouse]                 no mouse in the hardware description is the mouse "none" (a line XP has for
#                               x86 alone; a USB mouse is found by Plug and Play, and text setup then
#                               compared the name it had not found: STOP 1E in SpDetectMouse)
#   [SystemPartitionFiles]      the loader, osloader.efi, copied under the name the firmware starts,
#                               BOOTAA64.EFI (the third field of the line; text setup puts
#                               these files in \EFI\BOOT of the system partition, sputil.c)
#   [WinntDirectories]          SysWOW64; the native Agent in msagent64 (52, 24), the x86 one in msagent
#   the files                   symc810.sys, efifb.sys and osloader.efi in the lists text setup copies by
# The hardware identifiers of these devices are in [HardwareIdsDatabase] already.
use strict;
use warnings;

my ($sif, $layout) = @ARGV;
die "usage: xptxt64.pl TXTSETUP.SIF LAYOUT.INF\n" unless defined $layout;

sub slurp { my $f = shift; open(my $h, '<:raw', $f) or die "xptxt64: $f: $!\n"; local $/; my $t = <$h>; close $h; return $t }
sub spit { my ($f, $t) = @_; open(my $h, '>:raw', $f) or die "xptxt64: $f: $!\n"; print $h $t; close $h }

# the lines of a section replaced or added to; every section of the name (there is one)
sub section {
    my ($text, $name, $add, $keep) = @_;
    my $n = 0;
    $$text =~ s{(^\[\Q$name\E\]\r?\n)(.*?)(?=^\[)}{
        my ($head, $body) = ($1, $2); $n++;
        if ($keep) { $body = join('', grep { /^\s*(?:;|\r?$)/ || $keep->($_) } split(/(?<=\n)/, $body)) }
        my $new = '';
        for my $l (@$add) { my ($key) = $l =~ /^(\S+)/; $new .= "$l\r\n" unless $body =~ /^\Q$key\E\s*=/mi }
        $head . $new . $body
    }gmsie;
    die "xptxt64: no [$name]\n" unless $n;
}

my $t = slurp($sif);
section(\$t, 'BootBusExtenders.Load', ['pci      = pci.sys']);
section(\$t, 'SCSI.Load', ['symc810 = symc810.sys,4', 'pixpnvme = pixpnvme.sys,4'], sub { $_[0] =~ /^(bcmemmc|symc810|pixpnvme)\s*=/i });
section(\$t, 'HardwareIdsDatabase', ['PCI\\CC_010802 = "pixpnvme"']);
section(\$t, 'SCSI', ['symc810  = "LSI Logic 53C810 PCI SCSI Host Adapter"', 'pixpnvme = "Standard NVM Express Controller"']);
section(\$t, 'InputDevicesSupport.Load', ['usbehci  = usbehci.sys', 'usbohci  = usbohci.sys', 'usbuhci  = usbuhci.sys', 'usbhub   = usbhub.sys', 'hidusb   = hidusb.sys']);
section(\$t, 'Keyboard.Load', ['kbdhid = kbdhid.sys']);
section(\$t, 'Display.Load', ['efifb = efifb.sys']);
section(\$t, 'Map.Mouse', ['none     = "NO MOUSE"']);
section(\$t, 'Display', ['efifb    = "UEFI Frame Buffer",files.efifb']);
section(\$t, 'SystemPartitionFiles', ['osloader.efi,"",BOOTAA64.EFI'], sub { 0 });
$t =~ s/^(\[files\.pci\]\r?\n)/[files.efifb]\r\nefifb.sys,4\r\n\r\n$1/mi or die "xptxt64: no [files.pci]\n" unless $t =~ /^\[files\.efifb\]/mi;
spit($sif, $t);

# the directory of the 32-bit DLLs of a 64-bit system (the lines XP's layout has for its 64-bit platforms):
# the session manager makes its second directory of known DLLs from it, and ends without it (C0000034)
for my $f ($sif, $layout) {
    my $x = slurp($f);
    section(\$x, 'WinntDirectories', ['82 = SysWOW64']);
    # (and the native Agent in msagent64, as XP's 64-bit setup has it: the x86 Agent goes to msagent, where
    # x86 programs find it (build/make-wow64x86.sh, make-xptxtsetup.sh). The characters, msagent\chars, shared.)
    $x =~ s{(^\[WinntDirectories\]\r?\n)(.*?)(?=^\[)}{
        my ($head, $body) = ($1, $2);
        $body =~ s/^(\s*52\s*=\s*)msagent(\s*)$/${1}msagent64$2/mi or die "xptxt64: no folder 52 msagent in $f\n";
        $body =~ s/^(\s*24\s*=\s*)msagent\\intl(\s*)$/${1}msagent64\\intl$2/mi or die "xptxt64: no folder 24 msagent\\intl in $f\n";
        $head . $body
    }mse unless $x =~ /^\s*52\s*=\s*msagent64\s*$/mi;
    spit($f, $x);
}

# the paging file GUI setup runs with: XP gives every platform 100 to 250 MB; GUI setup of ARM64 came to
# the limit of that on a machine of 1 GB (peak commitment 655 MB of 660) and stood still in its WMI step
{
    my $x = slurp($sif);
    $x =~ s/^Pagefile\s*=.*?(\r?)$/Pagefile = 512,1024$1/mi or die "xptxt64: no Pagefile\n";
    spit($sif, $x);
}

# the base drivers are copied to every new system, whatever hardware text setup ran on: their lines of the
# file list say "always" (0) where the 32-bit port's left the copy to the hardware text setup found
for my $f ($sif, $layout) {
    my $x = slurp($f);
    for my $d (qw(bcmusb.sys bcmvideo.sys kbdclass.sys mouclass.sys pci.sys usbuhci.sys)) {
        $x =~ s/^(\Q$d\E\s*=\s*1,,,,,,[^,]*,4),[^,]*,[^,]*,/$1,0,0,/mi;
    }
    spit($f, $x);
}

# the two files, in the layout and in the copy of it txtsetup.sif begins with
for my $f ($sif, $layout) {
    my $x = slurp($f);
    unless ($x =~ /^symc810\.sys\s*=/mi) {
        $x =~ s/^(bcmvideo\.sys\s*=.*\r?\n)/$1symc810.sys  = 1,,,,,,4_,4,0,0,,1,4\r\nefifb.sys    = 1,,,,,,3_,4,0,0,,1,4\r\nosloader.efi = 1,,,,,,_x,,3,3\r\n/mi
            or die "xptxt64: no line of bcmvideo.sys in $f\n";
    }
    # (the NVM Express miniport and its INF)
    unless ($x =~ /^pixpnvme\.sys\s*=/mi) {
        $x =~ s/^(symc810\.sys\s*=.*\r?\n)/$1pixpnvme.sys = 1,,,,,,4_,4,0,0,,1,4\r\npixpnvme.inf = 1,,,,,,,20,0,0\r\npixpxhci.inf = 1,,,,,,,20,0,0\r\n/mi
            or die "xptxt64: no line of symc810.sys in $f\n";
    }
    spit($f, $x);
}
