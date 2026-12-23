@echo off
rem PiXP display update for ARM64 on a virtual machine: the frame buffer driver (efifb.sys) that also sets
rem the usual screen sizes by the registers of the display device (the SVGA device of VMware Fusion, the
rem Bochs display of QEMU and UTM). Run as Administrator from where the files are, a CD included; then
rem restart, and change the size in Display Properties > Settings. The driver in use is kept as
rem efifb.before-video; the log goes to the hard disk.
setlocal
set LOG=%SystemDrive%\pixpvideo-install.log
set S32=%windir%\system32
echo PiXP display update, %date% %time% > "%LOG%"
if not exist "%~dp0efifb.sys" (
    echo The files of the update are not beside this script.
    goto :end
)

echo Adding the catalog of the driver...
"%~dp0pixpcat.exe" add "%~dp0pixpvideo.cat" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0efifb.sys" >> "%LOG%" 2>&1

echo Keeping the driver in use as efifb.before-video ...
if not exist "%S32%\drivers\efifb.before-video" copy /y "%S32%\drivers\efifb.sys" "%S32%\drivers\efifb.before-video" >> "%LOG%" 2>&1

rem The cache of file protection first, then the file itself: file protection then finds the new file
rem where it looks, and the catalog above says it is the port's.
echo Copying the driver...
if exist "%S32%\dllcache\efifb.sys" copy /y "%~dp0efifb.sys" "%S32%\dllcache\efifb.sys" >> "%LOG%" 2>&1
copy /y "%~dp0efifb.sys" "%S32%\drivers\efifb.sys" >> "%LOG%" 2>&1
echo copy: %errorlevel% >> "%LOG%"
dir "%S32%\drivers\efifb.*" >> "%LOG%" 2>&1

echo.
echo Done. Restart the computer, then change the screen size in Display Properties.
echo The log is %LOG%

:end
endlocal
