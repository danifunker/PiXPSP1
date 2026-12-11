@echo off
rem PiXP audio update: what to run after the restart, with the USB sound device plugged in.
rem Writes test.log beside this script; a tone of a second, three notes and a tone of two seconds are to be heard.
setlocal
cd /d "%~dp0"
set LOG=%~dp0test.log
echo PiXP audio test, %date% %time% > "%LOG%"
ver >> "%LOG%"
echo == devices >> "%LOG%"
devcon status USB\* >> "%LOG%" 2>&1
devcon status SW\* >> "%LOG%" 2>&1
echo == wave, each output device >> "%LOG%"
sndtest wave 0 >> "%LOG%" 2>&1
sndtest wave 1 >> "%LOG%" 2>&1
sndtest wave 2 >> "%LOG%" 2>&1
echo == mixer >> "%LOG%"
sndtest mixer >> "%LOG%" 2>&1
echo == midi >> "%LOG%"
sndtest midi >> "%LOG%" 2>&1
echo == DirectSound, each device >> "%LOG%"
sndtest ds 1 >> "%LOG%" 2>&1
sndtest ds 2 >> "%LOG%" 2>&1
echo == recording (a device with a microphone) >> "%LOG%"
sndtest rec >> "%LOG%" 2>&1
echo == end >> "%LOG%"
echo The results are in %LOG%
endlocal
