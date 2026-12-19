@echo off
rem pixp-fix-wow64-services.cmd: repairs an ARM64 install (card 28, 29 or 30) whose x86 registrations overwrote
rem settings of 64-bit services: EventSystem's ServiceDll was SysWOW64\es.dll (event 7023 error 193, event 4609
rem 0x80080005), imapi and tlntsvr's ImagePath, IAS's ProductDir, the event message files. Run once, as an
rem administrator, from a 64-bit command prompt. Then registers CmdLib (eventquery.vbs, pagefileconfig.vbs),
rem which needs the scrobj.dll of 2026-12-19 or later. Cards from card 31 on do this in setup.
echo Re-registering the 64-bit service DLLs...
regsvr32 /s %windir%\system32\es.dll
if exist %windir%\system32\imapi.exe %windir%\system32\imapi.exe /regserver
%windir%\system32\tlntsvr.exe /Service
%windir%\system32\msiexec.exe /regserver /q
for %%f in (iassvcs iasacct iasads iashlpr iasnap iaspolcy iasrad iassam iassdo) do regsvr32 /s %windir%\system32\%%f.dll
echo Registering CmdLib...
regsvr32 /s %windir%\system32\cmdlib.wsc
if exist %windir%\syswow64\cmdlib.wsc %windir%\syswow64\regsvr32.exe /s %windir%\syswow64\cmdlib.wsc
echo Starting the COM+ Event System...
net start eventsystem
reg query "HKLM\SYSTEM\CurrentControlSet\Services\EventSystem\Parameters" /v ServiceDll
echo Done.
