@echo off
rem PiXP WDM audio for ARM64 on the Raspberry Pi: installs the WDM audio driver (bcmaudio.sys) on the audio
rem controller and disables the older sound driver (bcmsound.sys with bcmsnd32.dll), which it replaces.
rem Run as Administrator from the folder it was unpacked to, then restart. remove.cmd goes back.
setlocal
cd /d "%~dp0"
set LOG=%~dp0install.log
set D32=HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Drivers32
echo PiXP WDM audio, %date% %time% > "%LOG%"
if not exist bcmaudio.sys (
    echo The files of the update are not beside this script.
    goto :end
)

echo Adding the catalog of the driver...
"%~dp0pixpcat.exe" add "%~dp0raspiaud.cat" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0bcmaudio.sys" >> "%LOG%" 2>&1

echo Disabling the older sound driver...
sc config bcmsound start= disabled >> "%LOG%" 2>&1
for %%n in (wave9 midi9 aux9 mixer9) do reg delete "%D32%" /v %%n /f >> "%LOG%" 2>&1

echo Installing the WDM audio driver...
"%~dp0devcon.exe" hwids "ARC\AudioController" >> "%LOG%" 2>&1
"%~dp0devcon.exe" update "%~dp0raspiaud.inf" "ARC\AudioController" >> "%LOG%" 2>&1
echo devcon update: %errorlevel% >> "%LOG%"
"%~dp0devcon.exe" status "ARC\AudioController" >> "%LOG%" 2>&1

echo.
echo Done. Restart the computer: the new driver takes the sound hardware at the next start.
echo (The log is %LOG%.)
:end
endlocal
