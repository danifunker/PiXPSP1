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
rem The network provider: it tells Explorer what the drive is connected to (without it the drive is
rem called a "Disconnected Network Drive"). It is added to the list of providers once.
copy /y "%~dp0pixphgnp.dll" "%S32%\pixphgnp.dll" >> "%LOG%" 2>&1
set NP=HKLM\SYSTEM\CurrentControlSet\Services\pixphgfs\NetworkProvider
reg add %NP% /v Name /t REG_SZ /d "PiXP Shared Folders" /f >> "%LOG%" 2>&1
reg add %NP% /v ProviderPath /t REG_EXPAND_SZ /d "%%SystemRoot%%\System32\pixphgnp.dll" /f >> "%LOG%" 2>&1
reg add %NP% /v DeviceName /t REG_SZ /d "\Device\PixpHgfs" /f >> "%LOG%" 2>&1
set ORDER=HKLM\SYSTEM\CurrentControlSet\Control\NetworkProvider\Order
set PO=
for /f "tokens=2,*" %%a in ('reg query %ORDER% /v ProviderOrder ^| findstr /i ProviderOrder') do set PO=%%b
echo provider order: %PO% >> "%LOG%"
echo %PO% | findstr /i pixphgfs > "%TEMP%\pixphgfs.tmp"
if errorlevel 1 if not "%PO%"=="" reg add %ORDER% /v ProviderOrder /t REG_SZ /d "%PO%,pixphgfs" /f >> "%LOG%" 2>&1
if "%PO%"=="" reg add %ORDER% /v ProviderOrder /t REG_SZ /d "pixphgfs" /f >> "%LOG%" 2>&1

sc start pixphgfs >> "%LOG%" 2>&1
sc query pixphgfs >> "%LOG%" 2>&1
dir Z:\ >> "%LOG%" 2>&1

echo.
echo Done. The shared folders are drive Z: (after an update of the driver, and for the name of the
echo drive in My Computer, restart first).
echo The log is %LOG%

:end
endlocal
