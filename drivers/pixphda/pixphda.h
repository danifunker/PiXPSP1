/*++

Module Name:

    pixphda.h

Abstract:

    The registers of a High Definition Audio controller, the verbs and the
    parameters of its codecs, and the constants of the WDM audio driver for
    them (pixphda.cpp).

--*/

#ifndef _PIXPHDA_
#define _PIXPHDA_

//
// The registers of the controller.
//

#define HDA_GCAP                        0x00    // 16 bits
#define HDA_GCTL                        0x08
#define HDA_WAKEEN                      0x0C    // 16 bits
#define HDA_STATESTS                    0x0E    // 16 bits
#define HDA_INTCTL                      0x20
#define HDA_INTSTS                      0x24
#define HDA_CORBLBASE                   0x40
#define HDA_CORBUBASE                   0x44
#define HDA_CORBWP                      0x48    // 16 bits
#define HDA_CORBRP                      0x4A    // 16 bits
#define HDA_CORBCTL                     0x4C    // 8 bits
#define HDA_CORBSTS                     0x4D    // 8 bits
#define HDA_CORBSIZE                    0x4E    // 8 bits
#define HDA_RIRBLBASE                   0x50
#define HDA_RIRBUBASE                   0x54
#define HDA_RIRBWP                      0x58    // 16 bits
#define HDA_RINTCNT                     0x5A    // 16 bits
#define HDA_RIRBCTL                     0x5C    // 8 bits
#define HDA_RIRBSTS                     0x5D    // 8 bits
#define HDA_RIRBSIZE                    0x5E    // 8 bits
#define HDA_DPLBASE                     0x70
#define HDA_DPUBASE                     0x74
#define HDA_STREAM_BASE                 0x80
#define HDA_STREAM_SIZE                 0x20

#define HDA_GCAP_64OK                   0x0001
#define HDA_GCTL_CRST                   0x00000001
#define HDA_GCTL_UNSOL                  0x00000100
#define HDA_INT_GLOBAL                  0x80000000
#define HDA_INT_CONTROLLER              0x40000000
#define HDA_CORBRP_RESET                0x8000
#define HDA_CORBCTL_RUN                 0x02
#define HDA_RIRBWP_RESET                0x8000
#define HDA_RIRBCTL_INTERRUPT           0x01
#define HDA_RIRBCTL_RUN                 0x02
#define HDA_RIRBSTS_ALL                 0x05

//
// The registers of a stream, from its base.
//

#define HDA_SD_CTL                      0x00    // 8 bits here; the stream number is in the byte at 2
#define HDA_SD_TAG                      0x02    // 8 bits
#define HDA_SD_STS                      0x03    // 8 bits
#define HDA_SD_LPIB                     0x04
#define HDA_SD_CBL                      0x08
#define HDA_SD_LVI                      0x0C    // 16 bits
#define HDA_SD_FMT                      0x12    // 16 bits
#define HDA_SD_BDPL                     0x18
#define HDA_SD_BDPU                     0x1C

#define HDA_SD_CTL_RESET                0x01
#define HDA_SD_CTL_RUN                  0x02
#define HDA_SD_CTL_IOCE                 0x04
#define HDA_SD_STS_ALL                  0x1C

//
// The verbs of a codec and the parameters of its nodes.
//

#define HDA_VERB_GET_PARAMETER          0xF00
#define HDA_VERB_GET_CONNECTION_SELECT  0xF01
#define HDA_VERB_SET_CONNECTION_SELECT  0x701
#define HDA_VERB_GET_CONNECTION_LIST    0xF02
#define HDA_VERB_SET_POWER_STATE        0x705
#define HDA_VERB_SET_STREAM             0x706
#define HDA_VERB_SET_PIN_CONTROL        0x707
#define HDA_VERB_SET_EAPD               0x70C
#define HDA_VERB_GET_CONFIGURATION      0xF1C
#define HDA_VERB_SET_FORMAT             0x2     // 4 bits, with 16 of value
#define HDA_VERB_SET_AMPLIFIER          0x3     // 4 bits, with 16 of value

#define HDA_PARAMETER_VENDOR            0x00
#define HDA_PARAMETER_NODES             0x04
#define HDA_PARAMETER_FUNCTION          0x05
#define HDA_PARAMETER_WIDGET            0x09
#define HDA_PARAMETER_PIN               0x0C
#define HDA_PARAMETER_INPUT_AMPLIFIER   0x0D
#define HDA_PARAMETER_CONNECTIONS       0x0E
#define HDA_PARAMETER_OUTPUT_AMPLIFIER  0x12

#define HDA_FUNCTION_AUDIO              0x01

#define HDA_WIDGET_TYPE(Caps)           (((Caps) >> 20) & 0xF)
#define HDA_WIDGET_OUTPUT               0
#define HDA_WIDGET_INPUT                1
#define HDA_WIDGET_MIXER                2
#define HDA_WIDGET_SELECTOR             3
#define HDA_WIDGET_PIN                  4

#define HDA_WIDGET_INPUT_AMPLIFIER      0x00000002
#define HDA_WIDGET_OUTPUT_AMPLIFIER     0x00000004
#define HDA_WIDGET_OWN_AMPLIFIER        0x00000008
#define HDA_WIDGET_CONNECTIONS          0x00000100
#define HDA_WIDGET_DIGITAL              0x00000200

#define HDA_PIN_HEADPHONES              0x00000008
#define HDA_PIN_OUTPUT                  0x00000010
#define HDA_PIN_EAPD                    0x00010000

#define HDA_PIN_CONTROL_OUTPUT          0x40
#define HDA_PIN_CONTROL_HEADPHONES      0x80

#define HDA_AMPLIFIER_OUTPUT            0x8000
#define HDA_AMPLIFIER_INPUT             0x4000
#define HDA_AMPLIFIER_LEFT              0x2000
#define HDA_AMPLIFIER_RIGHT             0x1000

//
// The format of the stream: 48 kHz, 16 bits, two channels, as a stream
// and a converter are told it. The stream has the number 1.
//

#define HDA_FORMAT_48K_16_STEREO        0x0011
#define HDA_STREAM_NUMBER               1

#define WAVE_RATE                       48000
#define WAVE_BITS                       16
#define WAVE_CHANNELS                   2
#define WAVE_FRAME_SIZE                 (WAVE_BITS / 8 * WAVE_CHANNELS)

//
// The buffer of the stream: 8 parts of 10 ms, each of which ends with an
// interrupt. The memory of the controller: the ring of commands, the ring
// of responses, the list of the parts and the buffer.
//

#define WAVE_NOTIFY_MS                  10
#define WAVE_PART_SIZE                  (WAVE_RATE * WAVE_NOTIFY_MS / 1000 * WAVE_FRAME_SIZE)
#define WAVE_PARTS                      8
#define WAVE_BUFFER_SIZE                (WAVE_PART_SIZE * WAVE_PARTS)

#define HDA_MEMORY_CORB                 0x0000
#define HDA_MEMORY_RIRB                 0x0800
#define HDA_MEMORY_LIST                 0x1000
#define HDA_MEMORY_BUFFER               0x2000
#define HDA_MEMORY_SIZE                 (HDA_MEMORY_BUFFER + ((WAVE_BUFFER_SIZE + 0xFFF) & ~0xFFF))

#define HDA_MAXIMUM_WIDGETS             64
#define HDA_MAXIMUM_CONNECTIONS         16
#define HDA_MAXIMUM_PATH                8

//
// A node of the audio function, as the driver keeps it (and writes it to the
// registry, for a codec it finds no output of).
//

typedef struct _HDA_WIDGET {
    UCHAR Node;
    UCHAR Type;
    UCHAR ConnectionCount;
    UCHAR Used;
    ULONG Caps;
    ULONG PinCaps;
    ULONG Configuration;
    ULONG OutputAmplifier;
    ULONG InputAmplifier;
    UCHAR Connections[HDA_MAXIMUM_CONNECTIONS];
} HDA_WIDGET, *PHDA_WIDGET;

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

#define PIXPHDA_TAG                     'adhP'

#endif // _PIXPHDA_
