@echo off
rem PiXP update of 2026-12-22 for ARM64 on the Raspberry Pi: all of the board's memory on a Pi 5, the pool
rem sizing of the kernel, the shutdown screen on a Pi 5, and Ethernet, HDMI sound and wireless on a Pi 5.
rem Run as Administrator from the folder it was unpacked to, then restart.
rem   update.cmd            installs; finds the card's first partition (the one with arcfw64.bin) by itself
rem   update.cmd X:         the drive of that partition, if it is not found
setlocal
cd /d "%~dp0"
set LOG=%~dp0update.log
set S32=%windir%\system32
echo PiXP update of 2026-12-22, %date% %time% > "%LOG%"
if not exist arm64\ntoskrnl.exe (
    echo The files of the update are not beside this script.
    goto :end
)
set FAT=
if not "%~1"=="" set FAT=%~1
rem (the last one found stays: C: before D:)
if "%FAT%"=="" for %%d in (H G F E D C) do if exist %%d:\arcfw64.bin set FAT=%%d:
if "%FAT%"=="" (
    echo The partition with arcfw64.bin was not found. Give its drive: update.cmd X:
    echo no arcfw64.bin on C: to H: >> "%LOG%"
    goto :end
)
echo firmware partition %FAT% >> "%LOG%"

echo Adding the catalog of the update...
"%~dp0pixpcat.exe" add "%~dp0pi5upd.cat" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0arm64\ntoskrnl.exe" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0arm64\hal.dll" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0arm64\bcmeth.sys" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0arm64\bcmsound.sys" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0arm64\bcmwlan.sys" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0arm64\raspinet.inf" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0arm64\shell32.dll" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0arm64\shsvcs.dll" >> "%LOG%" 2>&1
"%~dp0pixpcat.exe" verify "%~dp0arm64\actxprxy.dll" >> "%LOG%" 2>&1

echo Keeping the files in use as *.before-1222 ...
if not exist "%S32%\ntoskrnl.before-1222" copy /y "%S32%\ntoskrnl.exe" "%S32%\ntoskrnl.before-1222" >> "%LOG%" 2>&1
if not exist "%S32%\hal.before-1222" copy /y "%S32%\hal.dll" "%S32%\hal.before-1222" >> "%LOG%" 2>&1
if not exist "%FAT%\arcfw64.before-1222" copy /y "%FAT%\arcfw64.bin" "%FAT%\arcfw64.before-1222" >> "%LOG%" 2>&1

rem The Windows source first, then the cache of file protection, then the files themselves: file
rem protection then finds the new file wherever it looks, and the catalog above says it is the port's.
if exist "%FAT%\arm64\layout.inf" (
    echo Copying to the Windows source %FAT%\arm64 ...
    copy /y arm64\ntoskrnl.exe "%FAT%\arm64\ntoskrnl.exe" >> "%LOG%" 2>&1
    copy /y arm64\ntkrnlmp.exe "%FAT%\arm64\ntkrnlmp.exe" >> "%LOG%" 2>&1
    copy /y arm64\hal.dll "%FAT%\arm64\hal.dll" >> "%LOG%" 2>&1
    copy /y arm64\bcmeth.sys "%FAT%\arm64\bcmeth.sys" >> "%LOG%" 2>&1
    copy /y arm64\bcmsound.sys "%FAT%\arm64\bcmsound.sys" >> "%LOG%" 2>&1
    copy /y arm64\bcmwlan.sys "%FAT%\arm64\bcmwlan.sys" >> "%LOG%" 2>&1
    copy /y arm64\raspinet.inf "%FAT%\arm64\raspinet.inf" >> "%LOG%" 2>&1
) else (
    echo no Windows source at %FAT%\arm64 >> "%LOG%"
)
if exist "%S32%\dllcache\ntoskrnl.exe" copy /y arm64\ntoskrnl.exe "%S32%\dllcache\ntoskrnl.exe" >> "%LOG%" 2>&1
if exist "%S32%\dllcache\hal.dll" copy /y arm64\hal.dll "%S32%\dllcache\hal.dll" >> "%LOG%" 2>&1
echo Copying the kernel and the HAL...
copy /y arm64\ntoskrnl.exe "%S32%\ntoskrnl.exe" >> "%LOG%" 2>&1
copy /y arm64\hal.dll "%S32%\hal.dll" >> "%LOG%" 2>&1
echo Copying the Ethernet, sound and wireless drivers...
copy /y arm64\raspinet.inf "%windir%\inf\raspinet.inf" >> "%LOG%" 2>&1
if exist "%windir%\inf\raspinet.PNF" del /f /q "%windir%\inf\raspinet.PNF" >> "%LOG%" 2>&1
copy /y arm64\bcmeth.sys "%S32%\drivers\bcmeth.sys" >> "%LOG%" 2>&1
copy /y arm64\bcmsound.sys "%S32%\drivers\bcmsound.sys" >> "%LOG%" 2>&1
copy /y arm64\bcmwlan.sys "%S32%\drivers\bcmwlan.sys" >> "%LOG%" 2>&1
echo Replacing the shell and the hardware detection service...
for %%f in (shell32.dll shsvcs.dll actxprxy.dll) do call :sysdll %%f
echo Copying the firmware to %FAT%\ ...
copy /y arcfw64.bin "%FAT%\arcfw64.bin" >> "%LOG%" 2>&1

set BAD=
fc /b arm64\ntoskrnl.exe "%S32%\ntoskrnl.exe" > nul
if errorlevel 1 set BAD=%BAD% ntoskrnl.exe
fc /b arm64\hal.dll "%S32%\hal.dll" > nul
if errorlevel 1 set BAD=%BAD% hal.dll
fc /b arcfw64.bin "%FAT%\arcfw64.bin" > nul
if errorlevel 1 set BAD=%BAD% arcfw64.bin
if not "%BAD%"=="" (
    echo NOT REPLACED:%BAD%. See update.log.
    echo not replaced:%BAD% >> "%LOG%"
    goto :end
)
echo done >> "%LOG%"
echo.
echo Done. Restart Windows.
echo To go back: copy the *.before-1222 files over ntoskrnl.exe and hal.dll in %S32%
echo and over arcfw64.bin on %FAT%, and restart.
:end
endlocal
goto :eof

rem A system DLL that is in use: the Windows source and the cache of file protection get the new file, the
rem old one is renamed away (a loaded DLL can be renamed, not written), then the new one takes its name.
:sysdll
if exist "%FAT%\arm64\layout.inf" copy /y arm64\%1 "%FAT%\arm64\%1" >> "%LOG%" 2>&1
if exist "%S32%\dllcache\%1" copy /y arm64\%1 "%S32%\dllcache\%1" >> "%LOG%" 2>&1
fc /b arm64\%1 "%S32%\%1" > nul
if not errorlevel 1 goto :eof
if exist "%S32%\%1.before-1222" del /f /q "%S32%\%1.before-1222" >> "%LOG%" 2>&1
ren "%S32%\%1" %1.before-1222 >> "%LOG%" 2>&1
copy /y arm64\%1 "%S32%\%1" >> "%LOG%" 2>&1
fc /b arm64\%1 "%S32%\%1" > nul
if errorlevel 1 echo NOT REPLACED: %1 & echo not replaced: %1 >> "%LOG%"
goto :eof
