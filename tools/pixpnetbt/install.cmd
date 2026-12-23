@echo off
rem PiXP fix of NetBT for ARM64: netbt.sys whose logging of a duplicate computer name on the network no longer
rem writes past its buffer (the system stopped with 0x0000000A ten seconds after the network started, when
rem another computer had its name). Run as Administrator from where the files are, a CD included; then
rem restart. The driver in use is kept as netbt.before-fix; the log goes to the hard disk.
setlocal
set LOG=%SystemDrive%\pixpnetbt-install.log
set S32=%windir%\system32
echo PiXP fix of NetBT, %date% %time% > "%LOG%"
if not exist "%~dp0netbt.sys" (
    echo The files of the update are not beside this script.
    goto :end
)

echo Adding the catalog of the driver...
"%~dp0pixpcat.exe" add "%~dp0pixpnetbt.cat" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0netbt.sys" >> "%LOG%" 2>&1

echo Keeping the driver in use as netbt.before-fix ...
if not exist "%S32%\drivers\netbt.before-fix" copy /y "%S32%\drivers\netbt.sys" "%S32%\drivers\netbt.before-fix" >> "%LOG%" 2>&1

rem The cache of file protection first, then the file itself: file protection then finds the new file
rem where it looks, and the catalog above says it is the port's.
echo Copying the driver...
if exist "%S32%\dllcache\netbt.sys" copy /y "%~dp0netbt.sys" "%S32%\dllcache\netbt.sys" >> "%LOG%" 2>&1
copy /y "%~dp0netbt.sys" "%S32%\drivers\netbt.sys" >> "%LOG%" 2>&1
echo copy: %errorlevel% >> "%LOG%"
dir "%S32%\drivers\netbt.*" >> "%LOG%" 2>&1

echo.
echo Done. Restart the computer.
echo The log is %LOG%

:end
endlocal
