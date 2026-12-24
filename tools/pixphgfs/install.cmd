@echo off
rem PiXP shared folders for ARM64 on a VMware machine: the file system driver that shows the folders the
rem host shares as drive Z:, each shared folder a directory at its root (Z:\name). Run as Administrator from
rem where the files are, a CD included. The drive is there at once and at every start of the system.
rem   install.cmd            drive Z:
rem   install.cmd X          another letter (takes effect at the next start of the driver)
setlocal
set LOG=%SystemDrive%\pixphgfs-install.log
set S32=%windir%\system32
echo PiXP shared folders, %date% %time% > "%LOG%"
if not exist "%~dp0pixphgfs.sys" (
    echo The files of the update are not beside this script.
    goto :end
)

echo Copying the driver...
copy /y "%~dp0pixphgfs.sys" "%S32%\drivers\pixphgfs.sys" >> "%LOG%" 2>&1
echo copy: %errorlevel% >> "%LOG%"

echo Registering the driver...
sc create pixphgfs type= filesys start= system error= normal binPath= system32\drivers\pixphgfs.sys DisplayName= "PiXP Shared Folders" >> "%LOG%" 2>&1
if not "%~1"=="" reg add HKLM\SYSTEM\CurrentControlSet\Services\pixphgfs\Parameters /v DriveLetter /t REG_SZ /d %~1 /f >> "%LOG%" 2>&1
sc start pixphgfs >> "%LOG%" 2>&1
sc query pixphgfs >> "%LOG%" 2>&1
dir Z:\ >> "%LOG%" 2>&1

echo.
echo Done. The shared folders are drive Z: (if a driver of this kind was running already, restart first).
echo The log is %LOG%

:end
endlocal
