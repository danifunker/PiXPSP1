@echo off
rem PiXP WDM audio: goes back to the older sound driver (bcmsound.sys with bcmsnd32.dll). The WDM driver stays
rem installed on the audio controller but is disabled. Run as Administrator, then restart.
setlocal
cd /d "%~dp0"
set LOG=%~dp0remove.log
set D32=HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Drivers32
echo PiXP WDM audio removal, %date% %time% > "%LOG%"

echo Disabling the WDM audio driver...
sc config bcmaudio start= disabled >> "%LOG%" 2>&1

echo Enabling the older sound driver...
sc config bcmsound start= auto >> "%LOG%" 2>&1
for %%n in (wave midi aux mixer) do reg add "%D32%" /v %%n9 /t REG_SZ /d bcmsnd32.dll /f >> "%LOG%" 2>&1

echo.
echo Done. Restart the computer.
endlocal
