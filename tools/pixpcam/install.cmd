@echo off
rem PiXP camera update for ARM64: the video capture driver for a USB video class camera (the virtual camera of
rem VMware Fusion) and the USB driver that can carry its stream. Run as Administrator from where the files
rem are, a CD included: they are copied to the hard disk and installed from there. Then restart (the USB
rem driver is replaced at the restart), and open Camera Settings from the Start menu: the picture, with
rem sliders for its colours, brightness and contrast.
setlocal
set P=%SystemDrive%\pixpcam
set LOG=%SystemDrive%\pixpcam-install.log
set S32=%windir%\system32
echo PiXP camera update, %date% %time% > "%LOG%"
if not exist "%~dp0pixpuvc.sys" (
    echo The files of the update are not beside this script.
    goto :end
)

echo Copying the files to %P%...
xcopy /e /i /y /q "%~dp0." "%P%" >> "%LOG%" 2>&1

echo Adding the catalog of the drivers...
"%P%\pixpcat.exe" add "%P%\pixpuvc.cat" >> "%LOG%" 2>&1
"%P%\pixpcat.exe" verify "%P%\pixpuvc.sys" >> "%LOG%" 2>&1
"%P%\pixpcat.exe" verify "%P%\bcmusb.sys" >> "%LOG%" 2>&1

echo Replacing the USB driver (kept as bcmusb.before-cam)...
if not exist "%S32%\drivers\bcmusb.before-cam" copy /y "%S32%\drivers\bcmusb.sys" "%S32%\drivers\bcmusb.before-cam" >> "%LOG%" 2>&1
if exist "%S32%\dllcache\bcmusb.sys" copy /y "%P%\bcmusb.sys" "%S32%\dllcache\bcmusb.sys" >> "%LOG%" 2>&1
copy /y "%P%\bcmusb.sys" "%S32%\drivers\bcmusb.sys" >> "%LOG%" 2>&1
echo copy: %errorlevel% >> "%LOG%"

echo Installing the camera driver...
"%P%\devcon.exe" hwids "USB\VID_0E0F&PID_000B" >> "%LOG%" 2>&1
"%P%\devcon.exe" update "%P%\pixpuvc.inf" "USB\VID_0E0F&PID_000B" >> "%LOG%" 2>&1
echo devcon update: %errorlevel% >> "%LOG%"
"%P%\devcon.exe" status "USB\VID_0E0F&PID_000B" >> "%LOG%" 2>&1

echo Installing Camera Settings...
copy /y "%P%\camset.exe" "%S32%\camset.exe" >> "%LOG%" 2>&1
if exist "%ALLUSERSPROFILE%\Start Menu\Camera Color.lnk" del "%ALLUSERSPROFILE%\Start Menu\Camera Color.lnk" >> "%LOG%" 2>&1
"%S32%\camset.exe" /shortcut
echo Start menu entry: %errorlevel% >> "%LOG%"

echo.
echo Done. Restart the computer, then open Camera Settings from the Start menu (All Programs).
echo The log is %LOG%

:end
endlocal
