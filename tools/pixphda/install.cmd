@echo off
rem PiXP High Definition Audio driver for ARM64: installs pixphda.sys on the High Definition Audio controller
rem of the machine (VMware Fusion; QEMU and UTM with intel-hda). Run as Administrator from where the files
rem are, a CD included: the files are copied to the hard disk and installed from there (setup asks for
rem the Windows CD when the files of a driver are on a CD), and the log is there. The sound device starts
rem without a restart if the controller does; restart if there is no sound.
setlocal
set P=%SystemDrive%\pixphda
set LOG=%SystemDrive%\pixphda-install.log
echo PiXP High Definition Audio driver, %date% %time% > "%LOG%"
if not exist "%~dp0pixphda.sys" (
    echo The files of the driver are not beside this script.
    goto :end
)

echo Copying the files to %P%...
xcopy /e /i /y /q "%~dp0." "%P%" >> "%LOG%" 2>&1

echo Adding the catalog of the driver...
"%P%\pixpcat.exe" add "%P%\pixphda.cat" >> "%LOG%" 2>&1
"%P%\pixpcat.exe" verify "%P%\pixphda.sys" >> "%LOG%" 2>&1

echo Installing the driver on the audio controller...
"%P%\devcon.exe" hwids "PCI\CC_0403" >> "%LOG%" 2>&1
"%P%\devcon.exe" update "%P%\pixphda.inf" "PCI\CC_0403" >> "%LOG%" 2>&1
echo devcon update: %errorlevel% >> "%LOG%"
"%P%\devcon.exe" status "PCI\CC_0403" >> "%LOG%" 2>&1
echo What the driver found: >> "%LOG%"
reg query HKLM\SYSTEM\CurrentControlSet\Services\pixphda\State >> "%LOG%" 2>&1

echo.
echo Done. Play a sound; restart if there is none.
echo The log is %LOG%

:end
endlocal
