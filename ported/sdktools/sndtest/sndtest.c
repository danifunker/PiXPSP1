/*++

Module Name:

    sndtest.c

Abstract:

    sndtest [wave [N] | mixer | midi | rec | ds [N] | dscap | all]: exercises the sound interfaces of the system
    and prints the result of each call. The port's own. N names a device where the default one is not the
    one to try (a machine with a legacy driver and a WDM one): the number of the wave output device, and for
    DirectSound the place in the list DirectSoundEnumerate gives (1 is the first after the primary driver).
        wave    the wave output and input devices and their capabilities; a 1 second tone of 440 Hz
                through waveOutOpen(WAVE_MAPPER) at 22050 Hz, 16 bit, mono (the mixer has to convert)
        mixer   every mixer device, its destination and source lines and their controls, the value
                of every volume and mute control
        midi    the MIDI output devices; three notes (C, E, G of the middle octave) through the
                MIDI mapper
        rec     2 seconds recorded through waveInOpen(WAVE_MAPPER) at 44100 Hz, 16 bit, stereo:
                the bytes that arrived, the time it took, the peak
        ds      DirectSound: the device's capabilities, the primary buffer, a secondary buffer with
                a 2 second tone of 660 Hz played to its end while the play cursor is read
        dscap   DirectSoundCapture: a 1 second capture buffer, the capture cursor read while it runs
        lat [MS [RATE]]   how far ahead of the sound a program is that plays the way games do: buffers of
                MS milliseconds (default 46) at RATE Hz (default 22050), 16 bit, stereo, two with the
                device at a time, the next written when one comes back, for 6 seconds. Each buffer
                should come back when its sound has played: the time by which they come back early
                is sound queued out of the program's sight, which the listener hears as a delay.
                Also the position the device reports, against the clock.
        gate    for a camera: a tone that plays all the time, let through by the mute of the device's
                output for 0.3 s as a bright line is printed. The beep after its line is what lies
                behind every buffer of Windows: the driver's ring, HDMI and the display.
        sync    for the ear: five beeps put into a stream that is already playing, each at the moment a
                bright line is printed, then three with the device opened for each. A beep that comes
                after its line is a delay behind the wave output; one late or cut only when the device
                was just opened is the display starting its sound again.

--*/

#define INITGUID
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <conio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <dsound.h>

static int Failures;

static void
CheckMm (
    const char *What,
    MMRESULT Result
    )
{
    printf("%-44s %s (%u)\n", What, Result == MMSYSERR_NOERROR ? "ok" : "FAILED", (unsigned)Result);
    if (Result != MMSYSERR_NOERROR) {
        Failures += 1;
    }
}

static void
CheckHr (
    const char *What,
    HRESULT Result
    )
{
    printf("%-44s %s (0x%08lx)\n", What, SUCCEEDED(Result) ? "ok" : "FAILED", (unsigned long)Result);
    if (FAILED(Result)) {
        Failures += 1;
    }
}

//
// A sine of the given frequency, 16 bit, in every channel.
//

static void
FillTone (
    short *Samples,
    DWORD Frames,
    DWORD Channels,
    DWORD Rate,
    double Frequency
    )
{
    DWORD i, c;

    for (i = 0; i < Frames; i += 1) {
        short v = (short)(10000.0 * sin(2.0 * 3.14159265358979 * Frequency * (double)i / (double)Rate));
        for (c = 0; c < Channels; c += 1) {
            Samples[i * Channels + c] = v;
        }
    }
}

static void
WaveTest (
    UINT Device
    )
{
    UINT n, i;
    WAVEOUTCAPSA oc;
    WAVEINCAPSA ic;
    WAVEFORMATEX f;
    HWAVEOUT h;
    WAVEHDR hdr;
    MMRESULT r;
    short *buf;
    DWORD start, waited;
    MMTIME t;

    n = waveOutGetNumDevs();
    printf("wave output devices: %u\n", n);
    for (i = 0; i < n; i += 1) {
        r = waveOutGetDevCapsA(i, &oc, sizeof(oc));
        if (r == MMSYSERR_NOERROR) {
            printf("  %u: \"%s\" formats 0x%08lx channels %u support 0x%lx\n", i, oc.szPname, oc.dwFormats, oc.wChannels, oc.dwSupport);
        } else {
            CheckMm("waveOutGetDevCaps", r);
        }
    }
    n = waveInGetNumDevs();
    printf("wave input devices: %u\n", n);
    for (i = 0; i < n; i += 1) {
        r = waveInGetDevCapsA(i, &ic, sizeof(ic));
        if (r == MMSYSERR_NOERROR) {
            printf("  %u: \"%s\" formats 0x%08lx channels %u\n", i, ic.szPname, ic.dwFormats, ic.wChannels);
        } else {
            CheckMm("waveInGetDevCaps", r);
        }
    }

    memset(&f, 0, sizeof(f));
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 1;
    f.nSamplesPerSec = 22050;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 2;
    f.nAvgBytesPerSec = 44100;
    r = waveOutOpen(&h, Device, &f, 0, 0, Device == WAVE_MAPPER ? CALLBACK_NULL : (CALLBACK_NULL | WAVE_MAPPED));
    if (Device == WAVE_MAPPER) {
        CheckMm("waveOutOpen(mapper, 22050 Hz mono)", r);
    } else {
        printf("device %u: ", Device);
        CheckMm("waveOutOpen(22050 Hz mono)", r);
    }
    if (r != MMSYSERR_NOERROR) {
        return;
    }
    buf = (short *)malloc(22050 * 2);
    FillTone(buf, 22050, 1, 22050, 440.0);
    memset(&hdr, 0, sizeof(hdr));
    hdr.lpData = (LPSTR)buf;
    hdr.dwBufferLength = 22050 * 2;
    CheckMm("waveOutPrepareHeader", waveOutPrepareHeader(h, &hdr, sizeof(hdr)));
    start = GetTickCount();
    CheckMm("waveOutWrite", waveOutWrite(h, &hdr, sizeof(hdr)));
    Sleep(500);
    t.wType = TIME_BYTES;
    r = waveOutGetPosition(h, &t, sizeof(t));
    printf("%-44s %s (%u): %lu bytes after %lu ms\n", "waveOutGetPosition", r == MMSYSERR_NOERROR ? "ok" : "FAILED", (unsigned)r, t.u.cb, GetTickCount() - start);
    while (!(hdr.dwFlags & WHDR_DONE) && GetTickCount() - start < 5000) {
        Sleep(20);
    }
    waited = GetTickCount() - start;
    printf("%-44s %s: done after %lu ms (1000 expected)\n", "the buffer played", (hdr.dwFlags & WHDR_DONE) ? "ok" : "FAILED", waited);
    if (!(hdr.dwFlags & WHDR_DONE)) {
        Failures += 1;
        waveOutReset(h);
    }
    CheckMm("waveOutUnprepareHeader", waveOutUnprepareHeader(h, &hdr, sizeof(hdr)));
    CheckMm("waveOutClose", waveOutClose(h));
    free(buf);
}

static void
MixerTest (
    void
    )
{
    UINT n, i;

    n = mixerGetNumDevs();
    printf("mixer devices: %u\n", n);
    for (i = 0; i < n; i += 1) {
        MIXERCAPSA caps;
        HMIXER h;
        MMRESULT r;
        DWORD d;

        r = mixerGetDevCapsA(i, &caps, sizeof(caps));
        if (r != MMSYSERR_NOERROR) {
            CheckMm("mixerGetDevCaps", r);
            continue;
        }
        printf("  %u: \"%s\" destinations %lu\n", i, caps.szPname, caps.cDestinations);
        r = mixerOpen(&h, i, 0, 0, MIXER_OBJECTF_MIXER);
        CheckMm("mixerOpen", r);
        if (r != MMSYSERR_NOERROR) {
            continue;
        }
        for (d = 0; d < caps.cDestinations; d += 1) {
            MIXERLINEA dl;
            DWORD s;
            int src;

            memset(&dl, 0, sizeof(dl));
            dl.cbStruct = sizeof(dl);
            dl.dwDestination = d;
            r = mixerGetLineInfoA((HMIXEROBJ)h, &dl, MIXER_GETLINEINFOF_DESTINATION);
            if (r != MMSYSERR_NOERROR) {
                CheckMm("mixerGetLineInfo(destination)", r);
                continue;
            }
            for (src = -1; src < (int)dl.cConnections; src += 1) {
                MIXERLINEA l;
                MIXERLINECONTROLSA lc;
                MIXERCONTROLA *ctl;
                DWORD c;

                if (src < 0) {
                    l = dl;
                    printf("    destination %lu \"%s\" type 0x%lx channels %lu controls %lu sources %lu\n", d, l.szName, l.dwComponentType, l.cChannels, l.cControls, l.cConnections);
                } else {
                    memset(&l, 0, sizeof(l));
                    l.cbStruct = sizeof(l);
                    l.dwDestination = d;
                    l.dwSource = (DWORD)src;
                    r = mixerGetLineInfoA((HMIXEROBJ)h, &l, MIXER_GETLINEINFOF_SOURCE);
                    if (r != MMSYSERR_NOERROR) {
                        CheckMm("mixerGetLineInfo(source)", r);
                        continue;
                    }
                    printf("      source %d \"%s\" type 0x%lx channels %lu controls %lu\n", src, l.szName, l.dwComponentType, l.cChannels, l.cControls);
                }
                if (l.cControls == 0) {
                    continue;
                }
                ctl = (MIXERCONTROLA *)calloc(l.cControls, sizeof(MIXERCONTROLA));
                memset(&lc, 0, sizeof(lc));
                lc.cbStruct = sizeof(lc);
                lc.dwLineID = l.dwLineID;
                lc.cControls = l.cControls;
                lc.cbmxctrl = sizeof(MIXERCONTROLA);
                lc.pamxctrl = ctl;
                r = mixerGetLineControlsA((HMIXEROBJ)h, &lc, MIXER_GETLINECONTROLSF_ALL);
                if (r != MMSYSERR_NOERROR) {
                    CheckMm("mixerGetLineControls", r);
                    free(ctl);
                    continue;
                }
                for (c = 0; c < l.cControls; c += 1) {
                    printf("        control \"%s\" type 0x%08lx", ctl[c].szName, ctl[c].dwControlType);
                    if (ctl[c].dwControlType == MIXERCONTROL_CONTROLTYPE_VOLUME || ctl[c].dwControlType == MIXERCONTROL_CONTROLTYPE_MUTE) {
                        MIXERCONTROLDETAILS cd;
                        MIXERCONTROLDETAILS_UNSIGNED v;

                        memset(&cd, 0, sizeof(cd));
                        cd.cbStruct = sizeof(cd);
                        cd.dwControlID = ctl[c].dwControlID;
                        cd.cChannels = 1;
                        cd.cbDetails = sizeof(v);
                        cd.paDetails = &v;
                        v.dwValue = 0;
                        r = mixerGetControlDetailsA((HMIXEROBJ)h, &cd, MIXER_GETCONTROLDETAILSF_VALUE);
                        if (r == MMSYSERR_NOERROR) {
                            printf(" value %lu (of %lu..%lu)", v.dwValue, ctl[c].Bounds.dwMinimum, ctl[c].Bounds.dwMaximum);
                        } else {
                            printf(" value FAILED (%u)", (unsigned)r);
                            Failures += 1;
                        }
                    }
                    printf("\n");
                }
                free(ctl);
            }
        }
        CheckMm("mixerClose", mixerClose(h));
    }
}

static void
MidiTest (
    void
    )
{
    UINT n, i;
    HMIDIOUT h;
    MMRESULT r;
    static const BYTE notes[3] = { 60, 64, 67 };

    n = midiOutGetNumDevs();
    printf("MIDI output devices: %u\n", n);
    for (i = 0; i < n; i += 1) {
        MIDIOUTCAPSA c;

        r = midiOutGetDevCapsA(i, &c, sizeof(c));
        if (r == MMSYSERR_NOERROR) {
            printf("  %u: \"%s\" technology %u voices %u notes %u\n", i, c.szPname, c.wTechnology, c.wVoices, c.wNotes);
        } else {
            CheckMm("midiOutGetDevCaps", r);
        }
    }
    r = midiOutOpen(&h, MIDI_MAPPER, 0, 0, CALLBACK_NULL);
    CheckMm("midiOutOpen(mapper)", r);
    if (r != MMSYSERR_NOERROR) {
        return;
    }
    for (i = 0; i < 3; i += 1) {
        r = midiOutShortMsg(h, 0x00000090 | ((DWORD)notes[i] << 8) | (100 << 16));
        CheckMm("midiOutShortMsg(note on)", r);
        Sleep(500);
        r = midiOutShortMsg(h, 0x00000080 | ((DWORD)notes[i] << 8));
        CheckMm("midiOutShortMsg(note off)", r);
    }
    Sleep(500);
    CheckMm("midiOutClose", midiOutClose(h));
}

static void
RecordTest (
    void
    )
{
    WAVEFORMATEX f;
    HWAVEIN h;
    WAVEHDR hdr[4];
    MMRESULT r;
    DWORD start, total, i, peak, waited;
    int done;

    memset(&f, 0, sizeof(f));
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 2;
    f.nSamplesPerSec = 44100;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 4;
    f.nAvgBytesPerSec = 176400;
    r = waveInOpen(&h, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL);
    CheckMm("waveInOpen(mapper, 44100 Hz stereo)", r);
    if (r != MMSYSERR_NOERROR) {
        return;
    }
    memset(hdr, 0, sizeof(hdr));
    for (i = 0; i < 4; i += 1) {
        hdr[i].lpData = (LPSTR)calloc(1, 88200);
        hdr[i].dwBufferLength = 88200;
        CheckMm("waveInPrepareHeader", waveInPrepareHeader(h, &hdr[i], sizeof(WAVEHDR)));
        CheckMm("waveInAddBuffer", waveInAddBuffer(h, &hdr[i], sizeof(WAVEHDR)));
    }
    start = GetTickCount();
    CheckMm("waveInStart", waveInStart(h));
    do {
        Sleep(20);
        done = 0;
        for (i = 0; i < 4; i += 1) {
            if (hdr[i].dwFlags & WHDR_DONE) {
                done += 1;
            }
        }
    } while (done < 4 && GetTickCount() - start < 8000);
    waited = GetTickCount() - start;
    total = 0;
    peak = 0;
    for (i = 0; i < 4; i += 1) {
        DWORD k;
        short *s = (short *)hdr[i].lpData;

        total += hdr[i].dwBytesRecorded;
        for (k = 0; k < hdr[i].dwBytesRecorded / 2; k += 1) {
            DWORD a = (DWORD)(s[k] < 0 ? -s[k] : s[k]);
            if (a > peak) {
                peak = a;
            }
        }
    }
    printf("%-44s %s: %d of 4 buffers, %lu bytes (352800 expected) in %lu ms (2000 expected), peak %lu\n", "recording", done == 4 ? "ok" : "FAILED", done, total, waited, peak);
    if (done != 4) {
        Failures += 1;
    }
    CheckMm("waveInReset", waveInReset(h));
    for (i = 0; i < 4; i += 1) {
        CheckMm("waveInUnprepareHeader", waveInUnprepareHeader(h, &hdr[i], sizeof(WAVEHDR)));
        free(hdr[i].lpData);
    }
    CheckMm("waveInClose", waveInClose(h));
}

static int DsWanted, DsSeen;
static GUID DsGuid;
static BOOL DsFound;

static BOOL CALLBACK
DsEnum (
    LPGUID Guid,
    LPCSTR Description,
    LPCSTR Module,
    LPVOID Context
    )
{
    printf("  %d: \"%s\" (%s)\n", DsSeen, Description, Module != NULL && Module[0] != 0 ? Module : "primary");
    if (DsSeen == DsWanted && Guid != NULL) {
        DsGuid = *Guid;
        DsFound = TRUE;
    }
    DsSeen += 1;
    return TRUE;
}

static void
DirectSoundTest (
    int Device
    )
{
    LPDIRECTSOUND ds = NULL;
    LPDIRECTSOUNDBUFFER primary = NULL, buffer = NULL;
    DSCAPS caps;
    DSBUFFERDESC desc;
    WAVEFORMATEX f;
    HRESULT hr;
    void *p1, *p2;
    DWORD n1, n2, start, play, write, status, last, wraps;

    DsWanted = Device;
    DsSeen = 0;
    DsFound = FALSE;
    printf("DirectSound devices:\n");
    CheckHr("DirectSoundEnumerate", DirectSoundEnumerateA(DsEnum, NULL));
    if (Device > 0 && !DsFound) {
        printf("no DirectSound device %d\n", Device);
        Failures += 1;
        return;
    }
    hr = DirectSoundCreate(Device > 0 ? &DsGuid : NULL, &ds, NULL);
    CheckHr(Device > 0 ? "DirectSoundCreate(the device asked for)" : "DirectSoundCreate", hr);
    if (FAILED(hr)) {
        return;
    }
    CheckHr("SetCooperativeLevel(priority)", IDirectSound_SetCooperativeLevel(ds, GetDesktopWindow(), DSSCL_PRIORITY));
    memset(&caps, 0, sizeof(caps));
    caps.dwSize = sizeof(caps);
    hr = IDirectSound_GetCaps(ds, &caps);
    CheckHr("GetCaps", hr);
    if (SUCCEEDED(hr)) {
        printf("  flags 0x%08lx (emulated driver: %s), secondary rates %lu..%lu, hardware mixing buffers %lu\n", caps.dwFlags, (caps.dwFlags & DSCAPS_EMULDRIVER) ? "yes" : "no", caps.dwMinSecondarySampleRate, caps.dwMaxSecondarySampleRate, caps.dwMaxHwMixingAllBuffers);
    }

    memset(&f, 0, sizeof(f));
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 2;
    f.nSamplesPerSec = 44100;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 4;
    f.nAvgBytesPerSec = 176400;

    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DSBCAPS_PRIMARYBUFFER;
    hr = IDirectSound_CreateSoundBuffer(ds, &desc, &primary, NULL);
    CheckHr("CreateSoundBuffer(primary)", hr);
    if (SUCCEEDED(hr)) {
        CheckHr("primary SetFormat(44100 Hz stereo)", IDirectSoundBuffer_SetFormat(primary, &f));
    }

    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DSBCAPS_GETCURRENTPOSITION2 | DSBCAPS_GLOBALFOCUS | DSBCAPS_CTRLVOLUME;
    desc.dwBufferBytes = 2 * 176400;
    desc.lpwfxFormat = &f;
    hr = IDirectSound_CreateSoundBuffer(ds, &desc, &buffer, NULL);
    CheckHr("CreateSoundBuffer(secondary, 2 s)", hr);
    if (SUCCEEDED(hr)) {
        hr = IDirectSoundBuffer_Lock(buffer, 0, 2 * 176400, &p1, &n1, &p2, &n2, 0);
        CheckHr("Lock", hr);
        if (SUCCEEDED(hr)) {
            FillTone((short *)p1, n1 / 4, 2, 44100, 660.0);
            CheckHr("Unlock", IDirectSoundBuffer_Unlock(buffer, p1, n1, p2, n2));
        }
        CheckHr("SetVolume(0)", IDirectSoundBuffer_SetVolume(buffer, DSBVOLUME_MAX));
        start = GetTickCount();
        CheckHr("Play", IDirectSoundBuffer_Play(buffer, 0, 0, 0));
        last = 0;
        wraps = 0;
        play = 0;
        do {
            Sleep(100);
            status = 0;
            IDirectSoundBuffer_GetStatus(buffer, &status);
            hr = IDirectSoundBuffer_GetCurrentPosition(buffer, &play, &write);
            if (FAILED(hr)) {
                CheckHr("GetCurrentPosition", hr);
                break;
            }
            if (play < last) {
                wraps += 1;
            }
            if (play != 0) {
                last = play;
            }
        } while ((status & DSBSTATUS_PLAYING) && GetTickCount() - start < 6000);
        printf("%-44s %s: stopped by itself %s after %lu ms (2000 expected), last play cursor %lu of 352800\n", "the buffer played", !(status & DSBSTATUS_PLAYING) && last > 300000 ? "ok" : "FAILED", (status & DSBSTATUS_PLAYING) ? "no" : "yes", GetTickCount() - start, last);
        if ((status & DSBSTATUS_PLAYING) || last <= 300000) {
            Failures += 1;
        }
        CheckHr("Stop", IDirectSoundBuffer_Stop(buffer));
        printf("secondary Release: %lu\n", IDirectSoundBuffer_Release(buffer));
    }
    if (primary != NULL) {
        printf("primary Release: %lu\n", IDirectSoundBuffer_Release(primary));
    }
    printf("DirectSound Release: %lu\n", IDirectSound_Release(ds));
}

static void
DirectSoundCaptureTest (
    void
    )
{
    LPDIRECTSOUNDCAPTURE dc = NULL;
    LPDIRECTSOUNDCAPTUREBUFFER buffer = NULL;
    DSCBUFFERDESC desc;
    DSCCAPS caps;
    WAVEFORMATEX f;
    HRESULT hr;
    DWORD capture, read, start, last, moved;

    hr = DirectSoundCaptureCreate(NULL, &dc, NULL);
    CheckHr("DirectSoundCaptureCreate", hr);
    if (FAILED(hr)) {
        return;
    }
    memset(&caps, 0, sizeof(caps));
    caps.dwSize = sizeof(caps);
    hr = IDirectSoundCapture_GetCaps(dc, &caps);
    CheckHr("capture GetCaps", hr);
    if (SUCCEEDED(hr)) {
        printf("  flags 0x%08lx formats 0x%08lx channels %lu\n", caps.dwFlags, caps.dwFormats, caps.dwChannels);
    }
    memset(&f, 0, sizeof(f));
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 2;
    f.nSamplesPerSec = 44100;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 4;
    f.nAvgBytesPerSec = 176400;
    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwBufferBytes = 176400;
    desc.lpwfxFormat = &f;
    hr = IDirectSoundCapture_CreateCaptureBuffer(dc, &desc, &buffer, NULL);
    CheckHr("CreateCaptureBuffer(1 s)", hr);
    if (SUCCEEDED(hr)) {
        CheckHr("capture Start(looping)", IDirectSoundCaptureBuffer_Start(buffer, DSCBSTART_LOOPING));
        start = GetTickCount();
        last = 0;
        moved = 0;
        do {
            Sleep(100);
            hr = IDirectSoundCaptureBuffer_GetCurrentPosition(buffer, &capture, &read);
            if (FAILED(hr)) {
                CheckHr("capture GetCurrentPosition", hr);
                break;
            }
            if (read != last) {
                moved += 1;
                last = read;
            }
        } while (GetTickCount() - start < 1500);
        printf("%-44s %s: the read cursor moved in %lu of 15 looks\n", "capturing", moved >= 8 ? "ok" : "FAILED", moved);
        if (moved < 8) {
            Failures += 1;
        }
        CheckHr("capture Stop", IDirectSoundCaptureBuffer_Stop(buffer));
        printf("capture buffer Release: %lu\n", IDirectSoundCaptureBuffer_Release(buffer));
    }
    printf("DirectSoundCapture Release: %lu\n", IDirectSoundCapture_Release(dc));
}

static void
LatencyTest (
    UINT Ms,
    UINT Rate
    )
{
    WAVEFORMATEX Format;
    WAVEHDR Header[2];
    HWAVEOUT Wave;
    HANDLE Event = CreateEvent(NULL, FALSE, FALSE, NULL);
    MMTIME Position;
    DWORD Bytes = (Rate * Ms / 1000) * 4;
    DWORD Start, Now, Written = 0, Done = 0, Next = 0, Worst = 0, Last = 0;
    UINT Index;

    Format.wFormatTag = WAVE_FORMAT_PCM;
    Format.nChannels = 2;
    Format.nSamplesPerSec = Rate;
    Format.wBitsPerSample = 16;
    Format.nBlockAlign = 4;
    Format.nAvgBytesPerSec = Rate * 4;
    Format.cbSize = 0;
    if (waveOutOpen(&Wave, WAVE_MAPPER, &Format, (DWORD_PTR)Event, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        printf("lat: waveOutOpen failed\n");
        Failures += 1;
        return;
    }

    printf("lat: buffers of %u ms (%lu bytes) at %u Hz, two at a time\n", Ms, Bytes, Rate);
    for (Index = 0; Index < 2; Index += 1) {
        memset(&Header[Index], 0, sizeof(WAVEHDR));
        Header[Index].lpData = calloc(1, Bytes);
        Header[Index].dwBufferLength = Bytes;
        waveOutPrepareHeader(Wave, &Header[Index], sizeof(WAVEHDR));
        Header[Index].dwFlags |= WHDR_DONE;
    }

    Start = GetTickCount();
    for (;;) {
        Now = GetTickCount() - Start;
        for (Index = 0; Index < 2; Index += 1) {
            if (Header[Index].dwFlags & WHDR_DONE) {
                if (Written != 0 || Index != 0) {
                    Done += Written > Done ? 1 : 0;
                }

                if (Now < 6000) {
                    Header[Index].dwFlags &= ~WHDR_DONE;
                    waveOutWrite(Wave, &Header[Index], sizeof(WAVEHDR));
                    Written += 1;
                }
            }
        }

        //
        // The sound written so far, less two buffers the device may rightly hold, against the clock.
        //

        if (Written > 2 && Written * Ms > Now + 2 * Ms && Written * Ms - Now - 2 * Ms > Worst) {
            Worst = Written * Ms - Now - 2 * Ms;
        }

        if (Now >= Next) {
            Position.wType = TIME_BYTES;
            waveOutGetPosition(Wave, &Position, sizeof(Position));
            printf("lat: %5lu ms: written %4lu buffers (%5lu ms of sound), position %5lu ms\n", Now, Written,
                   Written * Ms, Position.u.cb / (Rate * 4 / 1000));
            Next += 500;
        }

        if (Now >= 6000 && (Header[0].dwFlags & WHDR_DONE) && (Header[1].dwFlags & WHDR_DONE)) {
            break;
        }

        if (Now > 20000) {
            printf("lat: the buffers did not come back\n");
            Failures += 1;
            break;
        }

        WaitForSingleObject(Event, 20);
        Last = Now;
    }

    Now = GetTickCount() - Start;
    printf("lat: %lu buffers (%lu ms of sound) in %lu ms; the program was up to %lu ms ahead of the sound\n",
           Written, Written * Ms, Now, Worst);
    waveOutReset(Wave);
    for (Index = 0; Index < 2; Index += 1) {
        waveOutUnprepareHeader(Wave, &Header[Index], sizeof(WAVEHDR));
    }

    waveOutClose(Wave);
    CloseHandle(Event);
}

static void
SyncTest (
    void
    )
{
    WAVEFORMATEX Format;
    WAVEHDR Header[2];
    HWAVEOUT Wave;
    HANDLE Event = CreateEvent(NULL, FALSE, FALSE, NULL);
    HANDLE Console = GetStdHandle(STD_OUTPUT_HANDLE);
    const UINT Rate = 22050, Ms = 23;
    DWORD Frames = Rate * Ms / 1000, Bytes = Frames * 4;
    DWORD Start, Now, NextBeep = 3000, ToneLeft = 0, Phase = 0;
    UINT Index, Beep = 0, i;
    short *Samples;

    Format.wFormatTag = WAVE_FORMAT_PCM;
    Format.nChannels = 2;
    Format.nSamplesPerSec = Rate;
    Format.wBitsPerSample = 16;
    Format.nBlockAlign = 4;
    Format.nAvgBytesPerSec = Rate * 4;
    Format.cbSize = 0;

    //
    // Warm: the device plays silence all the time, and a tone goes into it at the moment the line is printed.
    //

    printf("sync: 5 beeps into a running stream. Is each beep WITH its line, or after it?\n");
    if (waveOutOpen(&Wave, WAVE_MAPPER, &Format, (DWORD_PTR)Event, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        printf("sync: waveOutOpen failed\n");
        Failures += 1;
        return;
    }

    for (Index = 0; Index < 2; Index += 1) {
        memset(&Header[Index], 0, sizeof(WAVEHDR));
        Header[Index].lpData = calloc(1, Bytes);
        Header[Index].dwBufferLength = Bytes;
        waveOutPrepareHeader(Wave, &Header[Index], sizeof(WAVEHDR));
        Header[Index].dwFlags |= WHDR_DONE;
    }

    Start = GetTickCount();
    while (Beep < 5 || ToneLeft != 0) {
        Now = GetTickCount() - Start;
        if (Beep < 5 && Now >= NextBeep) {
            Beep += 1;
            NextBeep += 2500;
            ToneLeft = Rate * 200 / 1000;
            SetConsoleTextAttribute(Console, BACKGROUND_RED | BACKGROUND_GREEN | BACKGROUND_BLUE | BACKGROUND_INTENSITY);
            printf("   >>>>>>>>   BEEP %u NOW   <<<<<<<<   \n", Beep);
            SetConsoleTextAttribute(Console, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
            fflush(stdout);
        }

        for (Index = 0; Index < 2; Index += 1) {
            if (Header[Index].dwFlags & WHDR_DONE) {
                Samples = (short *)Header[Index].lpData;
                for (i = 0; i < Frames; i += 1) {
                    short v = 0;
                    if (ToneLeft != 0) {
                        v = (short)(12000.0 * sin(6.283185307 * 880.0 * (double)Phase / Rate));
                        Phase += 1;
                        ToneLeft -= 1;
                    }
                    Samples[i * 2] = Samples[i * 2 + 1] = v;
                }
                Header[Index].dwFlags &= ~WHDR_DONE;
                waveOutWrite(Wave, &Header[Index], sizeof(WAVEHDR));
            }
        }

        WaitForSingleObject(Event, 10);
    }

    Sleep(1500);
    waveOutReset(Wave);
    for (Index = 0; Index < 2; Index += 1) {
        waveOutUnprepareHeader(Wave, &Header[Index], sizeof(WAVEHDR));
    }
    waveOutClose(Wave);

    //
    // Cold: the device is opened for each beep, after a pause in which the output stops.
    //

    printf("sync: 3 beeps, the device opened for each. Is each beep WITH its line, late, or cut short?\n");
    for (Beep = 1; Beep <= 3; Beep += 1) {
        WAVEHDR One;
        DWORD ToneFrames = Rate * 400 / 1000;

        Sleep(4000);
        memset(&One, 0, sizeof(One));
        One.lpData = malloc(ToneFrames * 4);
        One.dwBufferLength = ToneFrames * 4;
        Samples = (short *)One.lpData;
        for (i = 0; i < ToneFrames; i += 1) {
            Samples[i * 2] = Samples[i * 2 + 1] = (short)(12000.0 * sin(6.283185307 * 660.0 * (double)i / Rate));
        }
        SetConsoleTextAttribute(Console, BACKGROUND_RED | BACKGROUND_GREEN | BACKGROUND_BLUE | BACKGROUND_INTENSITY);
        printf("   >>>>>>>>   COLD BEEP %u NOW   <<<<<<<<   \n", Beep);
        SetConsoleTextAttribute(Console, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
        fflush(stdout);
        if (waveOutOpen(&Wave, WAVE_MAPPER, &Format, 0, 0, 0) == MMSYSERR_NOERROR) {
            waveOutPrepareHeader(Wave, &One, sizeof(One));
            waveOutWrite(Wave, &One, sizeof(One));
            Sleep(1500);
            waveOutReset(Wave);
            waveOutUnprepareHeader(Wave, &One, sizeof(One));
            waveOutClose(Wave);
        }
        free(One.lpData);
    }

    printf("sync: done\n");
    CloseHandle(Event);
}

static void
GateTest (
    void
    )
{
    LARGE_INTEGER Before, After, Frequency;
    DWORD Took[8];

    WAVEFORMATEX Format;
    WAVEHDR Header[4];
    HWAVEOUT Wave;
    HMIXER Mixer;
    MIXERLINEA Line;
    MIXERLINECONTROLSA Controls;
    MIXERCONTROLA Control;
    MIXERCONTROLDETAILS Details;
    MIXERCONTROLDETAILS_BOOLEAN Mute;
    HANDLE Console = GetStdHandle(STD_OUTPUT_HANDLE);
    const UINT Rate = 48000;
    DWORD Frames = Rate * 17, i;
    UINT Index, Beep;
    short *Samples;

    //
    // A tone that plays all the time, muted at the last stage of the device (the mute of its
    // destination line: the gain of the driver's own output), and let through for a moment as a
    // line is printed. What lies between the line and the beep is behind every buffer of Windows.
    //

    printf("gate: 6 beeps let through by the device's mute. Is each beep WITH its line?\n");
    if (mixerOpen(&Mixer, 0, 0, 0, MIXER_OBJECTF_MIXER) != MMSYSERR_NOERROR) {
        printf("gate: no mixer\n");
        Failures += 1;
        return;
    }

    memset(&Line, 0, sizeof(Line));
    Line.cbStruct = sizeof(Line);
    Line.dwComponentType = MIXERLINE_COMPONENTTYPE_DST_SPEAKERS;
    memset(&Controls, 0, sizeof(Controls));
    memset(&Control, 0, sizeof(Control));
    if (mixerGetLineInfoA((HMIXEROBJ)Mixer, &Line, MIXER_GETLINEINFOF_COMPONENTTYPE) == MMSYSERR_NOERROR) {
        Controls.cbStruct = sizeof(Controls);
        Controls.dwLineID = Line.dwLineID;
        Controls.dwControlType = MIXERCONTROL_CONTROLTYPE_MUTE;
        Controls.cControls = 1;
        Controls.cbmxctrl = sizeof(Control);
        Controls.pamxctrl = &Control;
    }

    if (Controls.cbStruct == 0 ||
        mixerGetLineControlsA((HMIXEROBJ)Mixer, &Controls, MIXER_GETLINECONTROLSF_ONEBYTYPE) != MMSYSERR_NOERROR) {
        printf("gate: the speakers have no mute\n");
        Failures += 1;
        mixerClose(Mixer);
        return;
    }

    printf("gate: mute control \"%s\" of \"%s\"\n", Control.szName, Line.szName);
    memset(&Details, 0, sizeof(Details));
    Details.cbStruct = sizeof(Details);
    Details.dwControlID = Control.dwControlID;
    Details.cChannels = 1;
    Details.cbDetails = sizeof(Mute);
    QueryPerformanceFrequency(&Frequency);
    Details.paDetails = &Mute;
    Mute.fValue = TRUE;
    mixerSetControlDetails((HMIXEROBJ)Mixer, &Details, MIXER_SETCONTROLDETAILSF_VALUE);

    Format.wFormatTag = WAVE_FORMAT_PCM;
    Format.nChannels = 2;
    Format.nSamplesPerSec = Rate;
    Format.wBitsPerSample = 16;
    Format.nBlockAlign = 4;
    Format.nAvgBytesPerSec = Rate * 4;
    Format.cbSize = 0;
    if (waveOutOpen(&Wave, WAVE_MAPPER, &Format, 0, 0, 0) != MMSYSERR_NOERROR) {
        printf("gate: waveOutOpen failed\n");
        Failures += 1;
        Mute.fValue = FALSE;
        mixerSetControlDetails((HMIXEROBJ)Mixer, &Details, MIXER_SETCONTROLDETAILSF_VALUE);
        mixerClose(Mixer);
        return;
    }

    //
    // One buffer of 17 seconds of the tone.
    //

    memset(&Header[0], 0, sizeof(WAVEHDR));
    Samples = malloc(Frames * 4);
    for (i = 0; i < Frames; i += 1) {
        Samples[i * 2] = Samples[i * 2 + 1] = (short)(12000.0 * sin(6.283185307 * 880.0 * (double)i / Rate));
    }

    Header[0].lpData = (LPSTR)Samples;
    Header[0].dwBufferLength = Frames * 4;
    waveOutPrepareHeader(Wave, &Header[0], sizeof(WAVEHDR));
    waveOutWrite(Wave, &Header[0], sizeof(WAVEHDR));
    Sleep(3000);
    for (Beep = 1; Beep <= 6; Beep += 1) {
        SetConsoleTextAttribute(Console, BACKGROUND_RED | BACKGROUND_GREEN | BACKGROUND_BLUE | BACKGROUND_INTENSITY);
        printf("   >>>>>>>>   GATE %u OPEN   <<<<<<<<   \n", Beep);
        SetConsoleTextAttribute(Console, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
        fflush(stdout);
        Mute.fValue = FALSE;
        QueryPerformanceCounter(&Before);
        mixerSetControlDetails((HMIXEROBJ)Mixer, &Details, MIXER_SETCONTROLDETAILSF_VALUE);
        QueryPerformanceCounter(&After);
        Took[Beep] = (DWORD)((After.QuadPart - Before.QuadPart) * 1000 / Frequency.QuadPart);
        Sleep(300);
        Mute.fValue = TRUE;
        mixerSetControlDetails((HMIXEROBJ)Mixer, &Details, MIXER_SETCONTROLDETAILSF_VALUE);
        Sleep(1700);
    }

    //
    // (How long the call that opens the gate took: the tone cannot come before it returns.)
    //

    printf("gate: the mixer call that opened the gate took %lu %lu %lu %lu %lu %lu ms\n",
           Took[1], Took[2], Took[3], Took[4], Took[5], Took[6]);

    waveOutReset(Wave);
    waveOutUnprepareHeader(Wave, &Header[0], sizeof(WAVEHDR));
    waveOutClose(Wave);
    free(Samples);
    Mute.fValue = FALSE;
    mixerSetControlDetails((HMIXEROBJ)Mixer, &Details, MIXER_SETCONTROLDETAILSF_VALUE);
    mixerClose(Mixer);
    printf("gate: done\n");
    Index = 0;
}

//
// key: a beep for every key pressed, for measuring from outside (the key is sent at a known moment, the beep
// found in a recording): how long the system takes from input to sound. "cold" writes the beep to a device
// that plays nothing else; "warm" has the device play silence in buffers of 23 ms, two queued, as a game's
// mixer does, and puts the beep into the next buffer it writes. q ends it.
//

static UINT KeyRate = 22050;
static UINT KeyBuffers = 2;
static HANDLE KeyEvent;

static void CALLBACK
KeyDone (
    HWAVEOUT Wave,
    UINT Message,
    DWORD_PTR Instance,
    DWORD_PTR First,
    DWORD_PTR Second
    )
{
    if (Message == WOM_DONE) {
        SetEvent(KeyEvent);
    }
}

static void
KeyTest (
    int Warm
    )
{
    WAVEFORMATEX Format;
    WAVEHDR Header[8], BeepHeader;
    HWAVEOUT Wave;
    HANDLE Event = CreateEvent(NULL, FALSE, FALSE, NULL);
    const UINT Rate = KeyRate, Ms = 23;
    DWORD Frames = Rate * Ms / 1000, Bytes = Frames * 4;
    DWORD BeepFrames = Rate * 150 / 1000, ToneLeft = 0, Phase = 0, i;
    UINT Index;
    short *Samples;
    int Key = 0;

    Format.wFormatTag = WAVE_FORMAT_PCM;
    Format.nChannels = 2;
    Format.nSamplesPerSec = Rate;
    Format.wBitsPerSample = 16;
    Format.nBlockAlign = 4;
    Format.nAvgBytesPerSec = Rate * 4;
    Format.cbSize = 0;
    KeyEvent = Event;
    if (waveOutOpen(&Wave, WAVE_MAPPER, &Format,
                    (Warm == 2) ? (DWORD_PTR)KeyDone : (DWORD_PTR)Event, 0,
                    (Warm == 2) ? CALLBACK_FUNCTION : CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        printf("key: waveOutOpen failed\n");
        Failures += 1;
        return;
    }

    memset(&BeepHeader, 0, sizeof(BeepHeader));
    BeepHeader.lpData = calloc(1, BeepFrames * 4);
    BeepHeader.dwBufferLength = BeepFrames * 4;
    FillTone((short *)BeepHeader.lpData, BeepFrames, 2, Rate, 1000.0);
    waveOutPrepareHeader(Wave, &BeepHeader, sizeof(WAVEHDR));
    BeepHeader.dwFlags |= WHDR_DONE;
    for (Index = 0; Index < KeyBuffers; Index += 1) {
        memset(&Header[Index], 0, sizeof(WAVEHDR));
        Header[Index].lpData = calloc(1, Bytes);
        Header[Index].dwBufferLength = Bytes;
        waveOutPrepareHeader(Wave, &Header[Index], sizeof(WAVEHDR));
        Header[Index].dwFlags |= WHDR_DONE;
    }

    printf("key (%s, %u Hz, %u buffers of %u frames%s): a beep for every key, q ends\n", Warm ? "warm" : "cold", Rate, KeyBuffers, Frames, (Warm == 2) ? ", callback function" : "");
    while (Key != 'q') {
        if (_kbhit()) {
            Key = _getch();
            if (Warm) {
                ToneLeft = BeepFrames;
                Phase = 0;
            } else if ((BeepHeader.dwFlags & WHDR_DONE) != 0) {
                BeepHeader.dwFlags &= ~WHDR_DONE;
                waveOutWrite(Wave, &BeepHeader, sizeof(WAVEHDR));
            }
        }

        if (!Warm) {
            Sleep(1);
            continue;
        }

        for (Index = 0; Index < KeyBuffers; Index += 1) {
            if ((Header[Index].dwFlags & WHDR_DONE) == 0) {
                continue;
            }

            Samples = (short *)Header[Index].lpData;
            for (i = 0; i < Frames; i += 1) {
                short v = 0;

                if (ToneLeft != 0) {
                    v = (short)(10000.0 * sin(2.0 * 3.14159265358979 * 1000.0 * (double)Phase / (double)Rate));
                    Phase += 1;
                    ToneLeft -= 1;
                }

                Samples[i * 2] = v;
                Samples[i * 2 + 1] = v;
            }

            Header[Index].dwFlags &= ~WHDR_DONE;
            waveOutWrite(Wave, &Header[Index], sizeof(WAVEHDR));
        }

        WaitForSingleObject(Event, (Warm == 2) ? INFINITE : 5);
    }

    waveOutReset(Wave);
    waveOutClose(Wave);
}

//
// key ds / key dswarm: the same through DirectSound. "ds" plays a buffer that holds the beep when a key is
// pressed; "dswarm" has a looping buffer of two pieces of 1024 frames at 44100 Hz and writes the piece the
// play cursor is not in, as SDL's DirectSound driver does, with the beep in the next piece written. Prints how
// far DirectSound's write cursor is ahead of its play cursor: what it holds by itself.
//

static void
DsKeyTest (
    int Warm
    )
{
    LPDIRECTSOUND ds = NULL;
    LPDIRECTSOUNDBUFFER primary = NULL, buffer = NULL;
    DSBUFFERDESC desc;
    DSCAPS caps;
    WAVEFORMATEX f;
    HRESULT hr;
    void *p1, *p2;
    DWORD n1, n2, play, write, i;
    const DWORD Rate = 44100, Piece = 1024 * 4, BeepFrames = 44100 * 150 / 1000;
    DWORD Bytes = Warm ? 2 * Piece : BeepFrames * 4;
    DWORD Last = 0, ToneLeft = 0, Phase = 0, Lead = 0, Leads = 0;
    int Key = 0;

    hr = DirectSoundCreate(NULL, &ds, NULL);
    if (FAILED(hr)) {
        printf("key: DirectSoundCreate failed 0x%08lx\n", hr);
        Failures += 1;
        return;
    }

    IDirectSound_SetCooperativeLevel(ds, GetDesktopWindow(), DSSCL_PRIORITY);
    memset(&caps, 0, sizeof(caps));
    caps.dwSize = sizeof(caps);
    IDirectSound_GetCaps(ds, &caps);
    memset(&f, 0, sizeof(f));
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 2;
    f.nSamplesPerSec = Rate;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 4;
    f.nAvgBytesPerSec = Rate * 4;
    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DSBCAPS_PRIMARYBUFFER;
    if (SUCCEEDED(IDirectSound_CreateSoundBuffer(ds, &desc, &primary, NULL))) {
        IDirectSoundBuffer_SetFormat(primary, &f);
    }

    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DSBCAPS_GETCURRENTPOSITION2 | DSBCAPS_GLOBALFOCUS;
    desc.dwBufferBytes = Bytes;
    desc.lpwfxFormat = &f;
    hr = IDirectSound_CreateSoundBuffer(ds, &desc, &buffer, NULL);
    if (FAILED(hr)) {
        printf("key: CreateSoundBuffer failed 0x%08lx\n", hr);
        Failures += 1;
        return;
    }

    if (SUCCEEDED(IDirectSoundBuffer_Lock(buffer, 0, Bytes, &p1, &n1, &p2, &n2, 0))) {
        if (Warm) {
            memset(p1, 0, n1);
        } else {
            FillTone((short *)p1, n1 / 4, 2, Rate, 1000.0);
        }

        IDirectSoundBuffer_Unlock(buffer, p1, n1, p2, n2);
    }

    printf("key (DirectSound %s, emulated driver: %s): a beep for every key, q ends\n",
           Warm ? "warm" : "cold", (caps.dwFlags & DSCAPS_EMULDRIVER) ? "yes" : "no");

    if (Warm) {
        IDirectSoundBuffer_Play(buffer, 0, 0, DSBPLAY_LOOPING);
    }

    while (Key != 'q') {
        if (_kbhit()) {
            Key = _getch();
            if (Warm) {
                ToneLeft = BeepFrames;
                Phase = 0;
            } else {
                IDirectSoundBuffer_Stop(buffer);
                IDirectSoundBuffer_SetCurrentPosition(buffer, 0);
                IDirectSoundBuffer_Play(buffer, 0, 0, 0);
            }
        }

        Sleep(1);
        if (!Warm) {
            continue;
        }

        if (FAILED(IDirectSoundBuffer_GetCurrentPosition(buffer, &play, &write))) {
            continue;
        }

        Lead += (write + Bytes - play) % Bytes;
        Leads += 1;
        if (play / Piece == Last) {
            continue;
        }

        //
        // The play cursor is in a new piece: the other one is written.
        //

        Last = play / Piece;
        if (SUCCEEDED(IDirectSoundBuffer_Lock(buffer, ((Last + 1) % 2) * Piece, Piece, &p1, &n1, &p2, &n2, 0))) {
            short *Samples = (short *)p1;

            for (i = 0; i < n1 / 4; i += 1) {
                short v = 0;

                if (ToneLeft != 0) {
                    v = (short)(10000.0 * sin(2.0 * 3.14159265358979 * 1000.0 * (double)Phase / (double)Rate));
                    Phase += 1;
                    ToneLeft -= 1;
                }

                Samples[i * 2] = v;
                Samples[i * 2 + 1] = v;
            }

            IDirectSoundBuffer_Unlock(buffer, p1, n1, p2, n2);
        }
    }

    if (Leads != 0) {
        printf("key: the write cursor was %lu ms ahead of the play cursor on average\n",
               (Lead / Leads) * 1000 / (Rate * 4));
    }

    IDirectSoundBuffer_Stop(buffer);
    IDirectSoundBuffer_Release(buffer);
    if (primary != NULL) {
        IDirectSoundBuffer_Release(primary);
    }

    IDirectSound_Release(ds);
}

int
__cdecl
main (
    int argc,
    char **argv
    )
{
    const char *what = argc > 1 ? argv[1] : "all";
    int all = strcmp(what, "all") == 0;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);
    if (strcmp(what, "key") == 0) {
        //
        // sndtest key [cold|warm|func [rate [buffers]]]: func is warm with a callback function that sets an
        // event the mixing loop waits for without a time limit, as SDL's wave driver does.
        //

        if (argc > 2 && (strcmp(argv[2], "ds") == 0 || strcmp(argv[2], "dswarm") == 0)) {
            DsKeyTest(strcmp(argv[2], "dswarm") == 0);
            return Failures;
        }

        if (argc > 3) {
            KeyRate = (UINT)atoi(argv[3]);
        }

        if (argc > 4 && atoi(argv[4]) >= 1 && atoi(argv[4]) <= 8) {
            KeyBuffers = (UINT)atoi(argv[4]);
        }

        KeyTest((argc > 2 && strcmp(argv[2], "func") == 0) ? 2 : (argc > 2 && strcmp(argv[2], "warm") == 0));
        return Failures;
    }

    if (strcmp(what, "gate") == 0) {
        GateTest();
        return Failures;
    }

    if (strcmp(what, "sync") == 0) {
        SyncTest();
        return Failures;
    }

    if (strcmp(what, "lat") == 0) {
        LatencyTest(argc > 2 ? (UINT)atoi(argv[2]) : 46, argc > 3 ? (UINT)atoi(argv[3]) : 22050);
        return Failures;
    }

    if (all || strcmp(what, "wave") == 0) {
        printf("== wave\n");
        WaveTest(argc > 2 && !all ? (UINT)atoi(argv[2]) : WAVE_MAPPER);
    }
    if (all || strcmp(what, "mixer") == 0) {
        printf("== mixer\n");
        MixerTest();
    }
    if (all || strcmp(what, "midi") == 0) {
        printf("== midi\n");
        MidiTest();
    }
    if (all || strcmp(what, "rec") == 0) {
        printf("== rec\n");
        RecordTest();
    }
    if (all || strcmp(what, "ds") == 0) {
        printf("== ds\n");
        DirectSoundTest(argc > 2 && !all ? atoi(argv[2]) : 0);
    }
    if (all || strcmp(what, "dscap") == 0) {
        printf("== dscap\n");
        DirectSoundCaptureTest();
    }
    CoUninitialize();
    printf("sndtest: %d failure(s)\n", Failures);
    return Failures != 0;
}
