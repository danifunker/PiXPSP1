/*++

Module Name:

    bcmaudio.h

Abstract:

    What the WDM audio driver of the Raspberry Pi (bcmaudio.cpp, an adapter
    driver of PortCls) uses of the output of drivers\bcmsound, which is built
    into it as its engine (BCMSOUND_WDM): the hardware started and stopped,
    and the wave output read from the buffer of the stream.

--*/

#ifndef _BCMAUDIO_
#define _BCMAUDIO_

extern "C" {

typedef struct _GLOBAL_DEVICE_INFO *PGLOBAL_DEVICE_INFO;

NTSTATUS
BcmSoundStart(
    IN PUNICODE_STRING RegistryPath,
    OUT PGLOBAL_DEVICE_INFO *GlobalInfo
    );

VOID
BcmSoundStop(
    IN PGLOBAL_DEVICE_INFO GlobalInfo
    );

VOID
OutputWaveSet(
    IN PGLOBAL_DEVICE_INFO GlobalInfo,
    IN PUCHAR Buffer,
    IN ULONG BufferSize,
    IN ULONG Rate,
    IN ULONG Bits,
    IN ULONG Channels
    );

BOOLEAN
OutputWaveRun(
    IN PGLOBAL_DEVICE_INFO GlobalInfo,
    IN BOOLEAN Run
    );

ULONG
OutputWavePosition(
    IN PGLOBAL_DEVICE_INFO GlobalInfo
    );

VOID
OutputWaveGain(
    IN PGLOBAL_DEVICE_INFO GlobalInfo,
    IN ULONG Left,
    IN ULONG Right
    );

VOID
OutputWaveNotify(
    IN PGLOBAL_DEVICE_INFO GlobalInfo,
    IN VOID (*Routine)(PVOID Context),
    IN PVOID Context
    );

VOID
OutputShutdown(
    IN PGLOBAL_DEVICE_INFO GlobalInfo
    );

}

//
// The format of the wave output: that of the engine's ring, which the
// kernel's mixer converts everything to.
//

#define WAVE_RATE                       48000
#define WAVE_BITS                       16
#define WAVE_CHANNELS                   2
#define WAVE_FRAME_SIZE                 (WAVE_BITS / 8 * WAVE_CHANNELS)

//
// The buffer of the stream (85 ms), and the interval the port is told of:
// the engine tells it of each half of its ring (5 ms), more often.
//

#define WAVE_BUFFER_SIZE                0x4000
#define WAVE_NOTIFY_MS                  10

//
// The volumes (16.16 dB): 0 to -48 dB in steps of 1 dB; the lowest is silence.
//

#define VOLUME_MAXIMUM                  0
#define VOLUME_MINIMUM                  (-48 * 0x10000)
#define VOLUME_STEP                     0x10000

//
// The nodes of the topology, in the order of the signal, and its pins.
//

#define NODE_WAVE_VOLUME                0
#define NODE_WAVE_MUTE                  1
#define NODE_MASTER_VOLUME              2
#define NODE_MASTER_MUTE                3
#define NODE_COUNT                      4

#define TOPOLOGY_PIN_WAVE               0
#define TOPOLOGY_PIN_OUTPUT             1

#define WAVE_PIN_RENDER                 0
#define WAVE_PIN_BRIDGE                 1

#define CHANNEL_LEFT                    0
#define CHANNEL_RIGHT                   1

#define BCMAUDIO_TAG                    'AmcB'

#endif // _BCMAUDIO_
