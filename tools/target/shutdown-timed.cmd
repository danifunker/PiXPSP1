@echo off
rem Notes the time, then shuts Windows down. After the next start, send to whoever looks at it:
rem   C:\shutdown-start.txt
rem   a copy of %SystemRoot%\system32\config\SysEvent.Evt
rem   a copy of %SystemRoot%\system32\config\AppEvent.Evt
rem (get-shutdown-logs.cmd makes those copies after the restart.)
echo shutdown asked at %date% %time% > %SystemDrive%\shutdown-start.txt
shutdown -s -t 0
