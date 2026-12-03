@echo off
rem The console came back at the size of a Remote Desktop session (the user's Pi 4, 2026-12-02); the
rem emulator does not show it. This writes down what the registry holds for the display, to compare.
rem Run it three times, each time from the console, with a word for the moment:
rem     collect before      at the console, at the right size, before any Remote Desktop session
rem     collect wrong       at the console, right after it came back at the smaller size
rem     collect fixed       after the size was set right again in Display Properties
rem Then send the three files mode-before.txt, mode-wrong.txt, mode-fixed.txt from this folder, and say
rem in which order things were done (logged on at the console first, or over Remote Desktop first) and
rem which size the Remote Desktop client used.
cd /d "%~dp0"
if "%1"=="" echo usage: collect before, collect wrong, or collect fixed & goto :eof
echo == %1, %date% %time% > mode-%1.txt
echo == hardware profile >> mode-%1.txt
reg query "HKLM\SYSTEM\CurrentControlSet\Hardware Profiles\Current\System\CurrentControlSet\Control\VIDEO" /s >> mode-%1.txt 2>&1
echo == the adapter's own key >> mode-%1.txt
reg query "HKLM\SYSTEM\CurrentControlSet\Control\Video" /s >> mode-%1.txt 2>&1
echo == the service >> mode-%1.txt
reg query "HKLM\SYSTEM\CurrentControlSet\Services\bcmvideo" /s >> mode-%1.txt 2>&1
echo == sessions >> mode-%1.txt
qwinsta >> mode-%1.txt 2>&1
echo written: mode-%1.txt
