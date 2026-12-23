@echo off
rem PiXP AHCI CD/DVD driver for ARM64: installs pixpahci.sys on the Serial ATA (AHCI) controller of the
rem machine, for the CD and DVD drive on it (VMware Fusion; QEMU and UTM with an AHCI controller).
rem Run as Administrator from where the files are, a CD included: the log goes to the hard disk. The drive appears without a restart if the
rem controller starts; restart if it does not.
setlocal
set LOG=%SystemDrive%\pixpahci-install.log
echo PiXP AHCI CD/DVD driver, %date% %time% > "%LOG%"
if not exist "%~dp0pixpahci.sys" (
    echo The files of the driver are not beside this script.
    goto :end
)

echo Adding the catalog of the driver...
"%~dp0pixpcat.exe" add "%~dp0pixpahci.cat" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0pixpahci.sys" >> "%LOG%" 2>&1

echo Installing the driver on the AHCI controller...
"%~dp0devcon.exe" hwids "PCI\CC_010601" >> "%LOG%" 2>&1
"%~dp0devcon.exe" update "%~dp0pixpahci.inf" "PCI\CC_010601" >> "%LOG%" 2>&1
echo devcon update: %errorlevel% >> "%LOG%"
"%~dp0devcon.exe" rescan >> "%LOG%" 2>&1
"%~dp0devcon.exe" status "PCI\CC_010601" >> "%LOG%" 2>&1

echo.
echo Done. Look for the CD drive in My Computer; restart if it is not there.
echo The log is %LOG%

:end
endlocal
