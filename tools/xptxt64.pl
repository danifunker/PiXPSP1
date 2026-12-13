#!/usr/bin/perl
# xptxt64.pl TXTSETUP.SIF LAYOUT.INF: what the setup information of the ARM64 port has besides that of the
# 32-bit port (build/make-xptxtsetup.sh, for the ARM64 mirror): the drivers of a machine with a PCI bus and
# UEFI (QEMU's virt), which text setup loads beside those of the Raspberry Pi. One setup medium starts on
# every machine of the port; the setup loader loads what the lists name and each driver finds its device
# or none.
#   [BootBusExtenders.Load]     the PCI bus driver
#   [SCSI.Load], [SCSI]         the LSI 53C810 (symc810.sys), and of the adapters XP lists only those the
#                               port has a driver and a machine for: the setup loader of ARM64 loads the
#                               whole list (it has no detection of adapters, boot\setup\arm64\arm64dtect.c)
#   [InputDevicesSupport.Load]  the USB host controllers of a PCI bus, the hub and the HID class driver
#   [Keyboard.Load]             the keyboard of the HID class
#   [Display.Load], [Display]   the frame buffer of the UEFI firmware (efifb.sys), with its file list
#   [Map.Mouse]                 no mouse in the hardware description is the mouse "none" (a line XP has for
#                               x86 alone; a USB mouse is found by Plug and Play, and text setup then
#                               compared the name it had not found: STOP 1E in SpDetectMouse)
#   [SystemPartitionFiles]      the loader, osloader.efi; its line of the file list renames it to the name the
#                               firmware starts, BOOTAA64.EFI (text setup puts
#                               these files in \EFI\BOOT of the system partition, sputil.c)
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
section(\$t, 'SCSI.Load', ['symc810 = symc810.sys,4'], sub { $_[0] =~ /^(bcmemmc|symc810)\s*=/i });
section(\$t, 'SCSI', ['symc810  = "LSI Logic 53C810 PCI SCSI Host Adapter"']);
section(\$t, 'InputDevicesSupport.Load', ['usbehci  = usbehci.sys', 'usbohci  = usbohci.sys', 'usbhub   = usbhub.sys', 'hidusb   = hidusb.sys']);
section(\$t, 'Keyboard.Load', ['kbdhid = kbdhid.sys']);
section(\$t, 'Display.Load', ['efifb = efifb.sys']);
section(\$t, 'Map.Mouse', ['none     = "NO MOUSE"']);
section(\$t, 'Display', ['efifb    = "UEFI Frame Buffer",files.efifb']);
section(\$t, 'SystemPartitionFiles', ['osloader.efi,""'], sub { 0 });
$t =~ s/^(\[files\.pci\]\r?\n)/[files.efifb]\r\nefifb.sys,4\r\n\r\n$1/mi or die "xptxt64: no [files.pci]\n" unless $t =~ /^\[files\.efifb\]/mi;
spit($sif, $t);

# the two files, in the layout and in the copy of it txtsetup.sif begins with
for my $f ($sif, $layout) {
    my $x = slurp($f);
    unless ($x =~ /^symc810\.sys\s*=/mi) {
        $x =~ s/^(bcmvideo\.sys\s*=.*\r?\n)/$1symc810.sys  = 1,,,,,,4_,4,1,,,1,4\r\nefifb.sys    = 1,,,,,,3_,4,1,,,1,4\r\nosloader.efi = 1,,,,,,_x,,3,3,BOOTAA64.EFI\r\n/mi
            or die "xptxt64: no line of bcmvideo.sys in $f\n";
    }
    spit($f, $x);
}
