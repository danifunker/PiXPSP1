@echo off
rem PiXP display update for ARM64 on a virtual machine: the frame buffer driver (efifb.sys) that also sets
rem the usual screen sizes by the registers of the display device (the SVGA device of VMware Fusion, the
rem boot display of QEMU and UTM), and on a VMware machine the guest service that makes the screen follow
rem the window, sets the clock from the host and carries clipboard text. Run as Administrator from where
rem the files are, a CD included; then restart, and change the size in Display Properties > Settings. The
rem driver in use is kept as efifb.before-video; the log goes to the hard disk.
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

rem The video port driver: with it a bug check is drawn when the screen is in another mode than the
rem firmware's (before, the screen kept its picture and the system looked frozen).
if exist "%~dp0videoprt.sys" (
    "%~dp0pixpcat.exe" verify "%~dp0videoprt.sys" >> "%LOG%" 2>&1
    if not exist "%S32%\drivers\videoprt.before-video" copy /y "%S32%\drivers\videoprt.sys" "%S32%\drivers\videoprt.before-video" >> "%LOG%" 2>&1
    if exist "%S32%\dllcache\videoprt.sys" copy /y "%~dp0videoprt.sys" "%S32%\dllcache\videoprt.sys" >> "%LOG%" 2>&1
    copy /y "%~dp0videoprt.sys" "%S32%\drivers\videoprt.sys" >> "%LOG%" 2>&1
)

rem The guest service for a VMware machine: it ends by itself on any other machine.
echo Installing the guest service...
if exist "%S32%\pixpvmt.exe" "%S32%\pixpvmt.exe" remove >> "%LOG%" 2>&1
copy /y "%~dp0pixpvmt.exe" "%S32%\pixpvmt.exe" >> "%LOG%" 2>&1
"%S32%\pixpvmt.exe" install >> "%LOG%" 2>&1
"%S32%\pixpvmt.exe" probe >> "%LOG%" 2>&1

echo.
echo Done. Restart the computer, then change the screen size in Display Properties.
echo The log is %LOG%

:end
endlocal
