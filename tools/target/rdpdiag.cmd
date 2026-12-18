@echo off
rem rdpdiag.cmd: what the display and Terminal Services have stored, for the console that comes back at
rem 640 by 480 after a Remote Desktop connection, and for a connection that drops. Run it on the board, at the
rem console, once right after a start (the console as it should be) and once when the console is at 640 by 480.
rem It writes C:\RDPDIAG-1.TXT, then -2, -3 ...: send those files. It changes nothing.
setlocal
set N=1
:next
if exist C:\RDPDIAG-%N%.TXT set /a N=%N%+1 & goto next
set O=C:\RDPDIAG-%N%.TXT
echo == %DATE% %TIME% > %O%
echo == devicemap >> %O%
reg query HKLM\HARDWARE\DEVICEMAP\VIDEO >> %O% 2>&1
echo == profile >> %O%
reg query "HKLM\SYSTEM\CurrentControlSet\Hardware Profiles\Current\System\CurrentControlSet\Control\VIDEO" /s >> %O% 2>&1
echo == control video >> %O%
reg query HKLM\SYSTEM\CurrentControlSet\Control\Video /s >> %O% 2>&1
echo == miniport >> %O%
reg query HKLM\SYSTEM\CurrentControlSet\Services\bcmvideo /s >> %O% 2>&1
echo == rdpdd >> %O%
reg query HKLM\SYSTEM\CurrentControlSet\Services\RDPDD /s >> %O% 2>&1
echo == winstations >> %O%
reg query "HKLM\SYSTEM\CurrentControlSet\Control\Terminal Server\WinStations\RDP-Tcp" >> %O% 2>&1
echo == sessions >> %O%
qwinsta >> %O% 2>&1
echo == network >> %O%
ipconfig /all >> %O% 2>&1
echo == wlan log >> %O%
if exist C:\WLAN.LOG type C:\WLAN.LOG >> %O%
echo Written: %O%
endlocal
