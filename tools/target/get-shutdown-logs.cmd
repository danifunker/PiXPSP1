@echo off
rem Run after the restart that follows shutdown-timed.cmd: gathers what a slow shutdown is judged by
rem into the folder shutdown-logs beside this script.
cd /d "%~dp0"
if not exist shutdown-logs md shutdown-logs
echo started again at %date% %time% > shutdown-logs\restart.txt
copy /y %SystemDrive%\shutdown-start.txt shutdown-logs\
copy /y "%SystemRoot%\system32\config\SysEvent.Evt" shutdown-logs\
copy /y "%SystemRoot%\system32\config\AppEvent.Evt" shutdown-logs\
sc query type= service state= all > shutdown-logs\services.txt
sc query type= driver > shutdown-logs\drivers.txt
ipconfig /all > shutdown-logs\ipconfig.txt
echo.
echo Done: zip the folder shutdown-logs and send it.
pause
