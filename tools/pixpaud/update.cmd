@echo off
rem PiXP update of 2026-12-11: the WDM audio stack and USB audio (32-bit ARM).
rem Run as Administrator from the folder it was unpacked to, then restart.
rem   update.cmd            installs
rem   update.cmd D:\arm     the folder of the Windows source, if it is not %SystemDrive%\arm
setlocal
cd /d "%~dp0"
set SRC=%SystemDrive%\arm
if not "%~1"=="" set SRC=%~1
set LOG=%~dp0update.log
echo PiXP audio update, %date% %time% > "%LOG%"
if not exist "%SRC%\layout.inf" (
    echo The Windows source was not found at %SRC%. Give its folder: update.cmd X:\arm
    echo no source at %SRC% >> "%LOG%"
    goto :end
)
if not exist arm\bcmusb.sys (
    echo The files of the update are not beside this script.
    goto :end
)
echo Adding the catalog of the update...
"%~dp0pixpcat.exe" add "%~dp0pixpaud.cat" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0arm\bcmusb.sys" >> "%LOG%" 2>&1
echo Copying the files to the Windows source %SRC% ...
copy /y arm\*.* "%SRC%\" >> "%LOG%" 2>&1
echo Copying the setup information...
copy /y arm\wdmaudio.inf "%windir%\inf\wdmaudio.inf" >> "%LOG%" 2>&1
if exist "%windir%\inf\wdmaudio.PNF" del /f /q "%windir%\inf\wdmaudio.PNF" >> "%LOG%" 2>&1
echo Copying the USB driver and its library...
if not exist "%windir%\system32\drivers\bcmusb.before-audio.sys" copy /y "%windir%\system32\drivers\bcmusb.sys" "%windir%\system32\drivers\bcmusb.before-audio.sys" >> "%LOG%" 2>&1
copy /y arm\bcmusb.sys "%windir%\system32\drivers\bcmusb.sys" >> "%LOG%" 2>&1
copy /y arm\usbd.sys "%windir%\system32\drivers\usbd.sys" >> "%LOG%" 2>&1
echo Copying the test programs...
copy /y sndtest.exe "%windir%\system32\sndtest.exe" >> "%LOG%" 2>&1
copy /y devcon.exe "%windir%\system32\devcon.exe" >> "%LOG%" 2>&1
fc /b arm\bcmusb.sys "%windir%\system32\drivers\bcmusb.sys" > nul
if errorlevel 1 (
    echo THE USB DRIVER WAS NOT REPLACED. See update.log.
    echo bcmusb.sys not replaced >> "%LOG%"
    goto :end
)
echo done >> "%LOG%"
echo.
echo Done. Restart Windows, then plug in the USB sound device.
echo To go back: copy %windir%\system32\drivers\bcmusb.before-audio.sys over bcmusb.sys and restart.
:end
endlocal
