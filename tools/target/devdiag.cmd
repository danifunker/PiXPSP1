@echo off
rem devdiag.cmd: the devices of the board as Windows has them, for a device with a yellow mark, an unknown
rem device or no sound. Run it on the board. It writes C:\DEVDIAG-1.TXT, then -2, -3 ...: send those files.
rem It changes nothing. It uses devcon.exe of the setup files (the folder arm64 of the card's first
rem partition) when it finds it; without it the registry part alone is written.
setlocal
set N=1
:next
if exist C:\DEVDIAG-%N%.TXT set /a N=%N%+1 & goto next
set O=C:\DEVDIAG-%N%.TXT
set DC=
for %%d in (C D E F G H) do if exist %%d:\arm64\devcon.exe set DC=%%d:\arm64\devcon.exe
if exist %SystemRoot%\system32\devcon.exe set DC=%SystemRoot%\system32\devcon.exe
echo == %DATE% %TIME% devcon: %DC% > %O%
ver >> %O%
if "%DC%"=="" goto nodevcon
echo == devices with a problem >> %O%
%DC% status * | find /v "Driver is running." >> %O% 2>&1
echo == every device and its state >> %O%
%DC% status * >> %O% 2>&1
echo == hardware ids >> %O%
%DC% hwids * >> %O% 2>&1
echo == driver files of the media class >> %O%
%DC% driverfiles =media >> %O% 2>&1
:nodevcon
echo == enum root >> %O%
reg query HKLM\SYSTEM\CurrentControlSet\Enum\Root /s >> %O% 2>&1
echo == enum arc and firmware >> %O%
reg query HKLM\SYSTEM\CurrentControlSet\Enum\ARC /s >> %O% 2>&1
reg query HKLM\SYSTEM\CurrentControlSet\Enum\ACPI_HAL /s >> %O% 2>&1
echo == firmware description >> %O%
reg query HKLM\HARDWARE\DESCRIPTION\System /s >> %O% 2>&1
echo == sound: the installed drivers >> %O%
reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Drivers32" >> %O% 2>&1
reg query HKLM\SYSTEM\CurrentControlSet\Services\bcmsound /s >> %O% 2>&1
reg query "HKCU\Software\Microsoft\Multimedia\Sound Mapper" >> %O% 2>&1
sc query bcmsound >> %O% 2>&1
sc query audiosrv >> %O% 2>&1
sc query wdmaud >> %O% 2>&1
echo == usb >> %O%
sc query bcmusb >> %O% 2>&1
reg query HKLM\SYSTEM\CurrentControlSet\Services\bcmusb /s >> %O% 2>&1
echo == system event log errors are not read here: Event Viewer, System, if asked >> %O%
echo Written: %O%
endlocal
