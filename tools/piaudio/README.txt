PiXP WDM audio for ARM64 on the Raspberry Pi (2026-12-22)

What it is
    bcmaudio.sys, a WDM audio driver for the Pi's sound (HDMI, and the headphone jack on boards that have one).
    It replaces the older sound driver (bcmsound.sys). With it DirectSound plays through the kernel's mixer
    instead of emulating itself on the wave output, which cost about half a second in games.

Install
    1. Unpack the folder anywhere on the Pi.
    2. Run install.cmd as Administrator.
    3. Restart.

Go back
    Run remove.cmd as Administrator and restart.

What changes
    - "Raspberry Pi Audio" appears under Sound, video and game controllers in Device Manager.
    - Volume Control shows Volume Control and Wave.
    - The FM synthesizer of the older driver is gone; MIDI plays through the Microsoft GS Wavetable SW Synth.
    - sound_output= and debug_sound= of CONFIG.TXT work as before (the log is still C:\SOUND.LOG).
