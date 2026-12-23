/*++

Module Name:

    pixphda.cpp

Abstract:

    A WDM audio driver for a High Definition Audio controller and the codec
    on its link (the sound device of VMware Fusion, of QEMU and of UTM): an
    adapter driver of PortCls with a wave filter (a miniport of the WaveCyclic
    port: one render stream, 48 kHz 16-bit stereo, which the kernel's mixer
    feeds) and a topology filter (the volume and the mute of the wave output
    and of the whole).

    The controller is reset and its rings of commands and responses are run
    by polling. The audio function of each codec is walked: every output pin
    that leads to a converter is opened (its path selected, the amplifiers on
    it at 0 dB, the pin driven) and the converter is given the stream, so
    that the sound leaves by whichever output the machine has connected. The
    stream plays a buffer of parts of 10 ms, each ending with an interrupt
    the port is told of; a timer tells it should the interrupts not come.
    The volumes are applied as the port copies into the buffer, which makes
    them the same with every codec.

    What the driver found is written under the State key of its service,
    with the nodes of a codec, for a machine where it finds no output.

--*/

#include <initguid.h>
#include <stdunk.h>
#include <portcls.h>
#include <ksdebug.h>
#include "pixphda.h"

extern "C" {

//
// Of ntddk.h, which PortCls's headers do not include (they are on wdm.h).
//

NTKERNELAPI
PVOID
MmAllocateContiguousMemorySpecifyCache(
    IN SIZE_T NumberOfBytes,
    IN PHYSICAL_ADDRESS LowestAcceptableAddress,
    IN PHYSICAL_ADDRESS HighestAcceptableAddress,
    IN PHYSICAL_ADDRESS BoundaryAddressMultiple,
    IN MEMORY_CACHING_TYPE CacheType
    );

NTKERNELAPI
PHYSICAL_ADDRESS
MmGetPhysicalAddress(
    IN PVOID BaseAddress
    );

NTSYSAPI
NTSTATUS
NTAPI
RtlCreateRegistryKey(
    IN ULONG RelativeTo,
    IN PWSTR Path
    );

NTKERNELAPI
VOID
MmFreeContiguousMemory(
    IN PVOID BaseAddress
    );

}

//
// The State key of the service.
//

static PWSTR StatePath;

static void
StateValue(
    PCWSTR Name,
    ULONG Type,
    PVOID Data,
    ULONG Length
    )
{
    if (StatePath != NULL) {
        RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, StatePath, Name, Type, Data, Length);
    }
}

static void
StateNumber(
    PCWSTR Name,
    ULONG Value
    )
{
    StateValue(Name, REG_DWORD, &Value, sizeof(ULONG));
}

static void
Delay(
    ULONG Milliseconds
    )
{
    LARGE_INTEGER Interval;

    Interval.QuadPart = -10000 * (LONGLONG)Milliseconds;
    KeDelayExecutionThread(KernelMode, FALSE, &Interval);
}

//
// The adapter: the controller, the codec, the stream and the volumes.
//

DEFINE_GUID(IID_IHdaAdapter, 0x3e0b7a16, 0x92c4, 0x4d5b, 0x8a, 0x61, 0x57, 0x0e, 0x2c, 0x9d, 0x44, 0xb3);

DECLARE_INTERFACE_(IHdaAdapter, IUnknown)
{
    DEFINE_ABSTRACT_UNKNOWN()

    STDMETHOD_(LONG, GetVolume)(THIS_ ULONG Node, ULONG Channel) PURE;
    STDMETHOD_(void, SetVolume)(THIS_ ULONG Node, ULONG Channel, LONG Level) PURE;
    STDMETHOD_(BOOL, GetMute)(THIS_ ULONG Node) PURE;
    STDMETHOD_(void, SetMute)(THIS_ ULONG Node, BOOL Mute) PURE;
    STDMETHOD_(ULONG, Gain)(THIS_ ULONG Channel) PURE;
    STDMETHOD_(PUCHAR, Buffer)(THIS) PURE;
    STDMETHOD_(PHYSICAL_ADDRESS, BufferPhysical)(THIS) PURE;
    STDMETHOD_(void, SetNotify)(THIS_ VOID (*Routine)(PVOID Context), PVOID Context) PURE;
    STDMETHOD_(void, StreamProgram)(THIS) PURE;
    STDMETHOD_(void, StreamRun)(THIS_ BOOLEAN Run) PURE;
    STDMETHOD_(ULONG, StreamPosition)(THIS) PURE;
};

typedef IHdaAdapter *PHDAADAPTER;

class CAdapter : public IHdaAdapter, public CUnknown
{
private:
    PUCHAR m_Registers;
    ULONG m_RegistersLength;
    PUCHAR m_Memory;
    PHYSICAL_ADDRESS m_MemoryPhysical;
    PULONG m_Corb;
    PULONG m_Rirb;
    ULONG m_CorbEntries;
    ULONG m_RirbEntries;
    ULONG m_RirbRead;
    ULONG m_Timeouts;
    ULONG m_Codec;
    ULONG m_FunctionOutputAmplifier;
    ULONG m_FunctionInputAmplifier;
    HDA_WIDGET m_Widgets[HDA_MAXIMUM_WIDGETS];
    ULONG m_WidgetCount;
    UCHAR m_Path[HDA_MAXIMUM_PATH];
    UCHAR m_PathSelect[HDA_MAXIMUM_PATH];
    ULONG m_PathLength;
    ULONG m_Outputs;
    ULONG m_StreamIndex;
    ULONG m_Stream;
    PINTERRUPTSYNC m_Sync;
    KTIMER m_Timer;
    KDPC m_Dpc;
    BOOLEAN m_TimerReady;
    BOOLEAN m_Running;
    ULONG m_Interrupts;
    ULONG m_InterruptsSeen;
    ULONG m_TimerNotifies;
    VOID (*m_Notify)(PVOID Context);
    PVOID m_NotifyContext;
    LONG m_Volume[2][2];                // wave and master; left and right
    BOOL m_Mute[2];
    ULONG m_Gain[2];

    ULONG Read32(ULONG Offset) { return READ_REGISTER_ULONG((PULONG)(m_Registers + Offset)); }
    USHORT Read16(ULONG Offset) { return READ_REGISTER_USHORT((PUSHORT)(m_Registers + Offset)); }
    UCHAR Read8(ULONG Offset) { return READ_REGISTER_UCHAR(m_Registers + Offset); }
    void Write32(ULONG Offset, ULONG Value) { WRITE_REGISTER_ULONG((PULONG)(m_Registers + Offset), Value); }
    void Write16(ULONG Offset, USHORT Value) { WRITE_REGISTER_USHORT((PUSHORT)(m_Registers + Offset), Value); }
    void Write8(ULONG Offset, UCHAR Value) { WRITE_REGISTER_UCHAR(m_Registers + Offset, Value); }

    BOOLEAN ResetController(void);
    void StartRings(void);
    BOOLEAN Command(ULONG Node, ULONG Verb, ULONG Value, PULONG Response);
    ULONG Parameter(ULONG Node, ULONG Id);
    void ReadFunction(ULONG First, ULONG Count);
    PHDA_WIDGET Widget(ULONG Node);
    BOOLEAN FindPath(ULONG Node, ULONG Depth, BOOLEAN Digital);
    void OpenPath(void);
    void OpenOutputs(void);
    void Apply(void);

    static NTSTATUS Interrupt(PINTERRUPTSYNC Sync, PVOID Context);
    static VOID TimerDpc(PKDPC Dpc, PVOID Context, PVOID Argument1, PVOID Argument2);

public:
    DECLARE_STD_UNKNOWN();
    DEFINE_STD_CONSTRUCTOR(CAdapter);
    ~CAdapter();

    NTSTATUS Init(PRESOURCELIST ResourceList);

    STDMETHODIMP_(LONG) GetVolume(ULONG Node, ULONG Channel);
    STDMETHODIMP_(void) SetVolume(ULONG Node, ULONG Channel, LONG Level);
    STDMETHODIMP_(BOOL) GetMute(ULONG Node);
    STDMETHODIMP_(void) SetMute(ULONG Node, BOOL Mute);
    STDMETHODIMP_(ULONG) Gain(ULONG Channel);
    STDMETHODIMP_(PUCHAR) Buffer(void);
    STDMETHODIMP_(PHYSICAL_ADDRESS) BufferPhysical(void);
    STDMETHODIMP_(void) SetNotify(VOID (*Routine)(PVOID Context), PVOID Context);
    STDMETHODIMP_(void) StreamProgram(void);
    STDMETHODIMP_(void) StreamRun(BOOLEAN Run);
    STDMETHODIMP_(ULONG) StreamPosition(void);
};

STDMETHODIMP
CAdapter::NonDelegatingQueryInterface(
    REFIID Interface,
    PVOID *Object
    )
{
    if (IsEqualGUIDAligned(Interface, IID_IUnknown)) {
        *Object = PVOID(PUNKNOWN(PHDAADAPTER(this)));

    } else if (IsEqualGUIDAligned(Interface, IID_IHdaAdapter)) {
        *Object = PVOID(PHDAADAPTER(this));

    } else {
        *Object = NULL;
        return STATUS_INVALID_PARAMETER;
    }

    PUNKNOWN(*Object)->AddRef();
    return STATUS_SUCCESS;
}

CAdapter::~CAdapter()
{
    if (m_Registers != NULL) {
        if (m_Stream != 0) {
            StreamRun(FALSE);
        }

        Write32(HDA_INTCTL, 0);
    }

    if (m_Sync != NULL) {
        m_Sync->Disconnect();
        m_Sync->Release();
    }

    if (m_Registers != NULL) {
        Write8(HDA_CORBCTL, 0);
        Write8(HDA_RIRBCTL, 0);
        MmUnmapIoSpace(m_Registers, m_RegistersLength);
    }

    if (m_Memory != NULL) {
        MmFreeContiguousMemory(m_Memory);
    }
}

BOOLEAN
CAdapter::ResetController(
    void
    )

/*++

Routine Description:

    This routine takes the controller into reset and out of it, after which
    the codecs on the link announce themselves.

Return Value:

    FALSE if the controller did not follow.

--*/

{
    ULONG Wait;
    ULONG Index;
    ULONG Streams;

    //
    // Nothing runs across the reset.
    //

    Write32(HDA_INTCTL, 0);
    Streams = ((Read16(HDA_GCAP) >> 8) & 0xF) + ((Read16(HDA_GCAP) >> 12) & 0xF);
    for (Index = 0; Index < Streams; Index += 1) {
        Write8(HDA_STREAM_BASE + Index * HDA_STREAM_SIZE + HDA_SD_CTL, 0);
    }

    Write8(HDA_CORBCTL, 0);
    Write8(HDA_RIRBCTL, 0);
    Write32(HDA_GCTL, Read32(HDA_GCTL) & ~HDA_GCTL_CRST);
    for (Wait = 0; (Read32(HDA_GCTL) & HDA_GCTL_CRST) != 0; Wait += 1) {
        if (Wait == 100) {
            return FALSE;
        }

        Delay(1);
    }

    Delay(2);
    Write32(HDA_GCTL, Read32(HDA_GCTL) | HDA_GCTL_CRST);
    for (Wait = 0; (Read32(HDA_GCTL) & HDA_GCTL_CRST) == 0; Wait += 1) {
        if (Wait == 100) {
            return FALSE;
        }

        Delay(1);
    }

    //
    // The codecs have 521 microseconds to ask for their addresses; no codec
    // sends what it was not asked for.
    //

    Delay(2);
    for (Wait = 0; Read16(HDA_STATESTS) == 0 && Wait < 50; Wait += 1) {
        Delay(1);
    }

    Write32(HDA_GCTL, Read32(HDA_GCTL) & ~HDA_GCTL_UNSOL);
    Write16(HDA_WAKEEN, 0);
    return TRUE;
}

static ULONG
RingSize(
    UCHAR Register,
    PUCHAR Code
    )

/*++

Routine Description:

    This routine picks the size of a ring from what its size register says
    the controller can do: the largest.

Arguments:

    Register - Supplies the value of the size register.

    Code - Receives the code of the size, for the register.

Return Value:

    The number of entries.

--*/

{
    if (Register & 0x40) {
        *Code = 2;
        return 256;
    }

    if (Register & 0x20) {
        *Code = 1;
        return 16;
    }

    if (Register & 0x10) {
        *Code = 0;
        return 2;
    }

    //
    // No size is named: the one that is set.
    //

    *Code = Register & 3;
    return *Code == 2 ? 256 : (*Code == 1 ? 16 : 2);
}

void
CAdapter::StartRings(
    void
    )

/*++

Routine Description:

    This routine sets the ring of commands and the ring of responses up in
    the memory of the controller and starts them. A response sets the status
    of its ring, which Command clears (a controller may hold the next
    command until then); the interrupt of the controller stays disabled.

--*/

{
    ULONG Wait;
    UCHAR Code;
    ULONGLONG Address;

    m_Corb = (PULONG)(m_Memory + HDA_MEMORY_CORB);
    m_Rirb = (PULONG)(m_Memory + HDA_MEMORY_RIRB);

    m_CorbEntries = RingSize(Read8(HDA_CORBSIZE), &Code);
    Write8(HDA_CORBSIZE, (UCHAR)((Read8(HDA_CORBSIZE) & ~3) | Code));
    Address = m_MemoryPhysical.QuadPart + HDA_MEMORY_CORB;
    Write32(HDA_CORBLBASE, (ULONG)Address);
    Write32(HDA_CORBUBASE, (ULONG)(Address >> 32));
    Write16(HDA_CORBWP, 0);
    Write16(HDA_CORBRP, HDA_CORBRP_RESET);
    for (Wait = 0; (Read16(HDA_CORBRP) & HDA_CORBRP_RESET) == 0 && Wait < 100; Wait += 1) {
        KeStallExecutionProcessor(50);
    }

    Write16(HDA_CORBRP, 0);
    for (Wait = 0; (Read16(HDA_CORBRP) & HDA_CORBRP_RESET) != 0 && Wait < 100; Wait += 1) {
        KeStallExecutionProcessor(50);
    }

    m_RirbEntries = RingSize(Read8(HDA_RIRBSIZE), &Code);
    Write8(HDA_RIRBSIZE, (UCHAR)((Read8(HDA_RIRBSIZE) & ~3) | Code));
    Address = m_MemoryPhysical.QuadPart + HDA_MEMORY_RIRB;
    Write32(HDA_RIRBLBASE, (ULONG)Address);
    Write32(HDA_RIRBUBASE, (ULONG)(Address >> 32));
    Write16(HDA_RIRBWP, HDA_RIRBWP_RESET);
    Write16(HDA_RINTCNT, 1);
    m_RirbRead = 0;

    Write8(HDA_RIRBSTS, HDA_RIRBSTS_ALL);
    Write8(HDA_RIRBCTL, HDA_RIRBCTL_RUN | HDA_RIRBCTL_INTERRUPT);
    Write8(HDA_CORBCTL, HDA_CORBCTL_RUN);
    for (Wait = 0; (Read8(HDA_CORBCTL) & HDA_CORBCTL_RUN) == 0 && Wait < 100; Wait += 1) {
        KeStallExecutionProcessor(50);
    }
}

BOOLEAN
CAdapter::Command(
    ULONG Node,
    ULONG Verb,
    ULONG Value,
    PULONG Response
    )

/*++

Routine Description:

    This routine sends a command to a node of the codec and waits for the
    response.

Arguments:

    Node - Supplies the node.

    Verb - Supplies the verb: one of 12 bits, with 8 bits of value, or one
        of 4 bits, with 16.

    Value - Supplies the value.

    Response - Receives the response, if not NULL; 0 if none came.

Return Value:

    FALSE if no response came in 200 ms.

--*/

{
    ULONG Word;
    ULONG Write;
    ULONG Hardware;
    ULONG Wait;
    ULONG Answer;
    ULONG Extended;

    if (Response != NULL) {
        *Response = 0;
    }

    //
    // A link that does not answer is not asked on and on.
    //

    if (m_Timeouts >= 8) {
        return FALSE;
    }

    Word = (m_Codec << 28) | (Node << 20);
    if (Verb < 0x10) {
        Word |= (Verb << 16) | (Value & 0xFFFF);

    } else {
        Word |= (Verb << 8) | (Value & 0xFF);
    }

    Write = ((Read16(HDA_CORBWP) & 0xFF) + 1) % m_CorbEntries;
    m_Corb[Write] = Word;
    Write16(HDA_CORBWP, (USHORT)Write);
    for (Wait = 0; Wait < 4000; Wait += 1) {
        Hardware = (Read16(HDA_RIRBWP) & 0xFF) % m_RirbEntries;
        while (m_RirbRead != Hardware) {
            m_RirbRead = (m_RirbRead + 1) % m_RirbEntries;
            Answer = m_Rirb[m_RirbRead * 2];
            Extended = m_Rirb[m_RirbRead * 2 + 1];
            Write8(HDA_RIRBSTS, HDA_RIRBSTS_ALL);

            //
            // What a codec sends unasked is not the response.
            //

            if ((Extended & 0x10) == 0) {
                if (Response != NULL) {
                    *Response = Answer;
                }

                return TRUE;
            }
        }

        KeStallExecutionProcessor(50);
    }

    m_Timeouts += 1;
    return FALSE;
}

ULONG
CAdapter::Parameter(
    ULONG Node,
    ULONG Id
    )
{
    ULONG Response;

    Command(Node, HDA_VERB_GET_PARAMETER, Id, &Response);
    return Response;
}

PHDA_WIDGET
CAdapter::Widget(
    ULONG Node
    )
{
    ULONG Index;

    for (Index = 0; Index < m_WidgetCount; Index += 1) {
        if (m_Widgets[Index].Node == Node) {
            return &m_Widgets[Index];
        }
    }

    return NULL;
}

void
CAdapter::ReadFunction(
    ULONG First,
    ULONG Count
    )

/*++

Routine Description:

    This routine reads the nodes of an audio function: what each is, its
    amplifiers, the nodes it takes its input from, and for a pin what it can
    do and what it is connected to.

Arguments:

    First, Count - Supply the nodes of the function.

--*/

{
    PHDA_WIDGET New;
    ULONG Node;
    ULONG Length;
    ULONG Offset;
    ULONG Response;
    ULONG Entry;
    ULONG Previous;
    ULONG Size;
    ULONG Part;
    BOOLEAN Long;

    m_WidgetCount = 0;
    for (Node = First; Node < First + Count && m_WidgetCount < HDA_MAXIMUM_WIDGETS; Node += 1) {
        New = &m_Widgets[m_WidgetCount];
        RtlZeroMemory(New, sizeof(HDA_WIDGET));
        New->Node = (UCHAR)Node;
        New->Caps = Parameter(Node, HDA_PARAMETER_WIDGET);
        New->Type = (UCHAR)HDA_WIDGET_TYPE(New->Caps);
        New->OutputAmplifier = m_FunctionOutputAmplifier;
        New->InputAmplifier = m_FunctionInputAmplifier;
        if (New->Caps & HDA_WIDGET_OWN_AMPLIFIER) {
            New->OutputAmplifier = Parameter(Node, HDA_PARAMETER_OUTPUT_AMPLIFIER);
            New->InputAmplifier = Parameter(Node, HDA_PARAMETER_INPUT_AMPLIFIER);
        }

        if (New->Type == HDA_WIDGET_PIN) {
            New->PinCaps = Parameter(Node, HDA_PARAMETER_PIN);
            Command(Node, HDA_VERB_GET_CONFIGURATION, 0, &New->Configuration);
        }

        if (New->Caps & HDA_WIDGET_CONNECTIONS) {

            //
            // The list comes in parts of four short entries or two long
            // ones; an entry with its highest bit set ends a range that the
            // entry before it starts.
            //

            Length = Parameter(Node, HDA_PARAMETER_CONNECTIONS);
            Long = (Length & 0x80) != 0;
            Length &= 0x7F;
            Size = Long ? 16 : 8;
            Previous = 0;
            for (Offset = 0; Offset < Length; Offset += 32 / Size) {
                Command(Node, HDA_VERB_GET_CONNECTION_LIST, Offset, &Response);
                for (Part = 0; Part < 32 / Size && Offset + Part < Length; Part += 1) {
                    Entry = (Response >> (Part * Size)) & ((1 << Size) - 1);
                    if (Entry & (1 << (Size - 1))) {
                        Entry &= (1 << (Size - 1)) - 1;
                        for (Previous += 1; Previous < Entry; Previous += 1) {
                            if (New->ConnectionCount < HDA_MAXIMUM_CONNECTIONS) {
                                New->Connections[New->ConnectionCount] = (UCHAR)Previous;
                                New->ConnectionCount += 1;
                            }
                        }
                    }

                    if (New->ConnectionCount < HDA_MAXIMUM_CONNECTIONS) {
                        New->Connections[New->ConnectionCount] = (UCHAR)Entry;
                        New->ConnectionCount += 1;
                    }

                    Previous = Entry;
                }
            }
        }

        m_WidgetCount += 1;
    }
}

BOOLEAN
CAdapter::FindPath(
    ULONG Node,
    ULONG Depth,
    BOOLEAN Digital
    )

/*++

Routine Description:

    This routine looks for a way from a node to an output converter through
    mixers and selectors, the first there is, and leaves it in m_Path with
    the input taken at each node in m_PathSelect.

Arguments:

    Node - Supplies the node: a pin at depth 0.

    Depth - Supplies the number of nodes before it on the way.

    Digital - Supplies whether a digital converter will do.

Return Value:

    TRUE if there is a way.

--*/

{
    PHDA_WIDGET This = Widget(Node);
    ULONG Index;

    if (This == NULL || Depth >= HDA_MAXIMUM_PATH) {
        return FALSE;
    }

    m_Path[Depth] = (UCHAR)Node;
    if (This->Type == HDA_WIDGET_OUTPUT) {
        if ((This->Caps & HDA_WIDGET_DIGITAL) && !Digital) {
            return FALSE;
        }

        m_PathLength = Depth + 1;
        return TRUE;
    }

    if (Depth != 0 && This->Type != HDA_WIDGET_MIXER && This->Type != HDA_WIDGET_SELECTOR) {
        return FALSE;
    }

    for (Index = 0; Index < This->ConnectionCount; Index += 1) {
        if (FindPath(This->Connections[Index], Depth + 1, Digital)) {
            m_PathSelect[Depth] = (UCHAR)Index;
            return TRUE;
        }
    }

    return FALSE;
}

void
CAdapter::OpenPath(
    void
    )

/*++

Routine Description:

    This routine opens the way of m_Path: every node on it powered, its input
    selected, its amplifiers at 0 dB and not muted; the pin driven, with its
    external amplifier on; the converter given the stream and its format.

--*/

{
    PHDA_WIDGET This;
    ULONG Depth;
    ULONG Control;

    for (Depth = 0; Depth < m_PathLength; Depth += 1) {
        This = Widget(m_Path[Depth]);
        This->Used = 1;
        Command(This->Node, HDA_VERB_SET_POWER_STATE, 0, NULL);
        if (Depth + 1 < m_PathLength) {
            if (This->Type != HDA_WIDGET_MIXER && This->ConnectionCount > 1) {
                Command(This->Node, HDA_VERB_SET_CONNECTION_SELECT, m_PathSelect[Depth], NULL);
            }

            if (This->Type != HDA_WIDGET_PIN && (This->Caps & HDA_WIDGET_INPUT_AMPLIFIER)) {
                Command(This->Node, HDA_VERB_SET_AMPLIFIER,
                        HDA_AMPLIFIER_INPUT | HDA_AMPLIFIER_LEFT | HDA_AMPLIFIER_RIGHT |
                            (m_PathSelect[Depth] << 8) | (This->InputAmplifier & 0x7F),
                        NULL);
            }
        }

        if (This->Caps & HDA_WIDGET_OUTPUT_AMPLIFIER) {
            Command(This->Node, HDA_VERB_SET_AMPLIFIER,
                    HDA_AMPLIFIER_OUTPUT | HDA_AMPLIFIER_LEFT | HDA_AMPLIFIER_RIGHT | (This->OutputAmplifier & 0x7F),
                    NULL);
        }

        if (This->Type == HDA_WIDGET_PIN) {
            Control = HDA_PIN_CONTROL_OUTPUT;
            if (This->PinCaps & HDA_PIN_HEADPHONES) {
                Control |= HDA_PIN_CONTROL_HEADPHONES;
            }

            Command(This->Node, HDA_VERB_SET_PIN_CONTROL, Control, NULL);
            if (This->PinCaps & HDA_PIN_EAPD) {
                Command(This->Node, HDA_VERB_SET_EAPD, 0x02, NULL);
            }
        }

        if (This->Type == HDA_WIDGET_OUTPUT) {
            Command(This->Node, HDA_VERB_SET_FORMAT, HDA_FORMAT_48K_16_STEREO, NULL);
            Command(This->Node, HDA_VERB_SET_STREAM, HDA_STREAM_NUMBER << 4, NULL);
        }
    }
}

void
CAdapter::OpenOutputs(
    void
    )

/*++

Routine Description:

    This routine opens every output of the audio function read: the analog
    pins something is connected to (line outputs, speakers, headphones); if
    there is none of those, any analog pin; if none again, any pin.

--*/

{
    PHDA_WIDGET This;
    ULONG Pass;
    ULONG Index;
    ULONG Device;
    ULONG Found = 0;

    for (Pass = 0; Pass < 3 && Found == 0; Pass += 1) {
        for (Index = 0; Index < m_WidgetCount; Index += 1) {
            This = &m_Widgets[Index];
            if (This->Type != HDA_WIDGET_PIN || (This->PinCaps & HDA_PIN_OUTPUT) == 0) {
                continue;
            }

            if (Pass < 2 && (This->Caps & HDA_WIDGET_DIGITAL)) {
                continue;
            }

            Device = (This->Configuration >> 20) & 0xF;
            if (Pass == 0 && ((This->Configuration >> 30) == 1 || Device > 2)) {
                continue;
            }

            if (FindPath(This->Node, 0, Pass == 2)) {
                OpenPath();
                Found += 1;
            }
        }
    }

    m_Outputs += Found;
}

NTSTATUS
CAdapter::Init(
    PRESOURCELIST ResourceList
    )

/*++

Routine Description:

    This routine starts the controller: maps its registers, resets it, starts
    its rings, opens the outputs of the codecs on its link, and sets up the
    first output stream and the interrupt.

Arguments:

    ResourceList - Supplies the resources of the device.

Return Value:

    The status.

--*/

{
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Memory;
    PHYSICAL_ADDRESS Highest;
    PHYSICAL_ADDRESS Lowest;
    PHYSICAL_ADDRESS Boundary;
    USHORT Capabilities;
    USHORT Codecs;
    ULONG Codec;
    ULONG Nodes;
    ULONG Node;
    ULONG Sub;
    ULONG Vendor;
    NTSTATUS Status;

    m_Volume[0][0] = m_Volume[0][1] = m_Volume[1][0] = m_Volume[1][1] = VOLUME_MAXIMUM;
    Apply();
    StateNumber(L"Stage", 1);
    if (ResourceList->NumberOfMemories() < 1) {
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    }

    Memory = ResourceList->FindTranslatedMemory(0);
    m_RegistersLength = Memory->u.Memory.Length;
    m_Registers = (PUCHAR)MmMapIoSpace(Memory->u.Memory.Start, m_RegistersLength, MmNonCached);
    if (m_Registers == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    StateNumber(L"Stage", 2);
    if (!ResetController()) {
        return STATUS_IO_DEVICE_ERROR;
    }

    Capabilities = Read16(HDA_GCAP);
    Codecs = Read16(HDA_STATESTS);
    StateNumber(L"Capabilities", Capabilities);
    StateNumber(L"Codecs", Codecs);
    if ((Capabilities >> 12) == 0) {
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    }

    //
    // The memory of the controller, within the first 4 GB unless it takes
    // addresses of 64 bits.
    //

    Lowest.QuadPart = 0;
    Boundary.QuadPart = 0;
    Highest.QuadPart = (Capabilities & HDA_GCAP_64OK) ? ~(ULONGLONG)0 : 0xFFFFFFFF;
    m_Memory = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(HDA_MEMORY_SIZE, Lowest, Highest, Boundary, MmCached);
    if (m_Memory == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(m_Memory, HDA_MEMORY_SIZE);
    m_MemoryPhysical = MmGetPhysicalAddress(m_Memory);
    StateNumber(L"Stage", 3);
    StartRings();

    //
    // The audio functions of the codecs.
    //

    for (Codec = 0; Codec < 15; Codec += 1) {
        if ((Codecs & (1 << Codec)) == 0) {
            continue;
        }

        m_Codec = Codec;
        Vendor = Parameter(0, HDA_PARAMETER_VENDOR);
        Nodes = Parameter(0, HDA_PARAMETER_NODES);
        StateNumber(L"Vendor", Vendor);
        for (Node = (Nodes >> 16) & 0xFF; Node < ((Nodes >> 16) & 0xFF) + (Nodes & 0xFF); Node += 1) {
            if ((Parameter(Node, HDA_PARAMETER_FUNCTION) & 0xFF) != HDA_FUNCTION_AUDIO) {
                continue;
            }

            Command(Node, HDA_VERB_SET_POWER_STATE, 0, NULL);
            Delay(10);
            m_FunctionOutputAmplifier = Parameter(Node, HDA_PARAMETER_OUTPUT_AMPLIFIER);
            m_FunctionInputAmplifier = Parameter(Node, HDA_PARAMETER_INPUT_AMPLIFIER);
            Sub = Parameter(Node, HDA_PARAMETER_NODES);
            ReadFunction((Sub >> 16) & 0xFF, Sub & 0xFF);
            OpenOutputs();
            StateValue(L"Nodes", REG_BINARY, m_Widgets, m_WidgetCount * sizeof(HDA_WIDGET));
        }
    }

    StateNumber(L"Timeouts", m_Timeouts);
    StateNumber(L"Outputs", m_Outputs);
    StateNumber(L"Stage", 4);
    if (m_Outputs == 0) {
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    }

    //
    // The first output stream: they follow the input streams.
    //

    m_StreamIndex = (Capabilities >> 8) & 0xF;
    m_Stream = HDA_STREAM_BASE + m_StreamIndex * HDA_STREAM_SIZE;
    StreamProgram();

    KeInitializeTimerEx(&m_Timer, NotificationTimer);
    KeInitializeDpc(&m_Dpc, TimerDpc, this);
    m_TimerReady = TRUE;
    Status = PcNewInterruptSync(&m_Sync, NULL, ResourceList, 0, InterruptSyncModeNormal);
    if (NT_SUCCESS(Status)) {
        Status = m_Sync->RegisterServiceRoutine(Interrupt, this, FALSE);
        if (NT_SUCCESS(Status)) {
            Status = m_Sync->Connect();
        }

        if (!NT_SUCCESS(Status)) {
            m_Sync->Release();
            m_Sync = NULL;
        }

    } else {
        m_Sync = NULL;
    }

    //
    // Without the interrupt the timer alone tells the port.
    //

    StateNumber(L"InterruptStatus", Status);
    StateNumber(L"Stage", 5);
    return STATUS_SUCCESS;
}

NTSTATUS
CAdapter::Interrupt(
    PINTERRUPTSYNC Sync,
    PVOID Context
    )
{
    CAdapter *This = (CAdapter *)Context;
    ULONG Status;

    Status = This->Read32(HDA_INTSTS);
    if (Status == 0 || Status == 0xFFFFFFFF) {
        return STATUS_UNSUCCESSFUL;
    }

    if (Status & (1 << This->m_StreamIndex)) {
        This->Write8(This->m_Stream + HDA_SD_STS, HDA_SD_STS_ALL);
        This->m_Interrupts += 1;
        if (This->m_Notify != NULL) {
            This->m_Notify(This->m_NotifyContext);
        }
    }

    if (Status & HDA_INT_CONTROLLER) {
        This->Write8(HDA_RIRBSTS, HDA_RIRBSTS_ALL);
    }

    return STATUS_SUCCESS;
}

VOID
CAdapter::TimerDpc(
    PKDPC Dpc,
    PVOID Context,
    PVOID Argument1,
    PVOID Argument2
    )
{
    CAdapter *This = (CAdapter *)Context;

    //
    // The port is told if no interrupt told it since the last time.
    //

    if (This->m_Running && This->m_Interrupts == This->m_InterruptsSeen && This->m_Notify != NULL) {
        This->m_TimerNotifies += 1;
        This->m_Notify(This->m_NotifyContext);
    }

    This->m_InterruptsSeen = This->m_Interrupts;
}

STDMETHODIMP_(void)
CAdapter::SetNotify(
    VOID (*Routine)(PVOID Context),
    PVOID Context
    )
{
    //
    // Set and cleared with the stream stopped.
    //

    if (Routine == NULL) {
        m_Notify = NULL;
        m_NotifyContext = NULL;

    } else {
        m_NotifyContext = Context;
        m_Notify = Routine;
    }
}

STDMETHODIMP_(void)
CAdapter::StreamProgram(
    void
    )

/*++

Routine Description:

    This routine resets the stream and gives it its buffer again, as a list
    of parts each of which ends with an interrupt, its format and its number:
    it starts at the start of the buffer.

--*/

{
    PULONG List = (PULONG)(m_Memory + HDA_MEMORY_LIST);
    ULONGLONG Address;
    ULONG Part;
    ULONG Wait;

    StreamRun(FALSE);
    Write8(m_Stream + HDA_SD_CTL, HDA_SD_CTL_RESET);
    for (Wait = 0; (Read8(m_Stream + HDA_SD_CTL) & HDA_SD_CTL_RESET) == 0 && Wait < 200; Wait += 1) {
        KeStallExecutionProcessor(50);
    }

    Write8(m_Stream + HDA_SD_CTL, 0);
    for (Wait = 0; (Read8(m_Stream + HDA_SD_CTL) & HDA_SD_CTL_RESET) != 0 && Wait < 200; Wait += 1) {
        KeStallExecutionProcessor(50);
    }

    for (Part = 0; Part < WAVE_PARTS; Part += 1) {
        Address = m_MemoryPhysical.QuadPart + HDA_MEMORY_BUFFER + Part * WAVE_PART_SIZE;
        List[Part * 4] = (ULONG)Address;
        List[Part * 4 + 1] = (ULONG)(Address >> 32);
        List[Part * 4 + 2] = WAVE_PART_SIZE;
        List[Part * 4 + 3] = 1;
    }

    Address = m_MemoryPhysical.QuadPart + HDA_MEMORY_LIST;
    Write8(m_Stream + HDA_SD_TAG, HDA_STREAM_NUMBER << 4);
    Write32(m_Stream + HDA_SD_CBL, WAVE_BUFFER_SIZE);
    Write16(m_Stream + HDA_SD_LVI, WAVE_PARTS - 1);
    Write16(m_Stream + HDA_SD_FMT, HDA_FORMAT_48K_16_STEREO);
    Write32(m_Stream + HDA_SD_BDPL, (ULONG)Address);
    Write32(m_Stream + HDA_SD_BDPU, (ULONG)(Address >> 32));
    Write8(m_Stream + HDA_SD_STS, HDA_SD_STS_ALL);
}

STDMETHODIMP_(void)
CAdapter::StreamRun(
    BOOLEAN Run
    )
{
    LARGE_INTEGER Due;

    if (Run == m_Running) {
        return;
    }

    if (Run) {
        m_Running = TRUE;
        Write32(HDA_INTCTL, HDA_INT_GLOBAL | (1 << m_StreamIndex));
        Write8(m_Stream + HDA_SD_CTL, HDA_SD_CTL_RUN | HDA_SD_CTL_IOCE);
        Due.QuadPart = -10000 * WAVE_NOTIFY_MS;
        KeSetTimerEx(&m_Timer, Due, WAVE_NOTIFY_MS, &m_Dpc);

    } else {
        m_Running = FALSE;
        if (m_TimerReady) {
            KeCancelTimer(&m_Timer);
        }

        Write8(m_Stream + HDA_SD_CTL, 0);
        Write32(HDA_INTCTL, 0);
        Write8(m_Stream + HDA_SD_STS, HDA_SD_STS_ALL);
        StateNumber(L"Interrupts", m_Interrupts);
        StateNumber(L"TimerNotifies", m_TimerNotifies);
    }
}

STDMETHODIMP_(ULONG)
CAdapter::StreamPosition(
    void
    )
{
    return Read32(m_Stream + HDA_SD_LPIB) % WAVE_BUFFER_SIZE;
}

STDMETHODIMP_(PUCHAR)
CAdapter::Buffer(
    void
    )
{
    return m_Memory + HDA_MEMORY_BUFFER;
}

STDMETHODIMP_(PHYSICAL_ADDRESS)
CAdapter::BufferPhysical(
    void
    )
{
    PHYSICAL_ADDRESS Address;

    Address.QuadPart = m_MemoryPhysical.QuadPart + HDA_MEMORY_BUFFER;
    return Address;
}

void
CAdapter::Apply(
    void
    )

/*++

Routine Description:

    This routine sets the gains of the wave output (0 to 0x10000) from the
    volumes: the sum of the two in dB, a table within 6 dB and a halving for
    each 6 dB; silence when muted or at the lowest level of either.

--*/

{
    static const ULONG Table[6] = { 0x10000, 0xE429, 0xCB59, 0xB53C, 0xA186, 0x8FF6 };
    ULONG Channel;
    ULONG Gain;
    LONG Level;
    ULONG Decibels;

    for (Channel = 0; Channel < 2; Channel += 1) {
        Gain = 0;
        if (!m_Mute[0] && !m_Mute[1] && m_Volume[0][Channel] > VOLUME_MINIMUM &&
            m_Volume[1][Channel] > VOLUME_MINIMUM) {

            Level = m_Volume[0][Channel] + m_Volume[1][Channel];
            Decibels = (ULONG)(-Level + 0x8000) >> 16;
            Gain = Table[Decibels % 6] >> (Decibels / 6);
        }

        m_Gain[Channel] = Gain;
    }
}

STDMETHODIMP_(ULONG)
CAdapter::Gain(
    ULONG Channel
    )
{
    return m_Gain[Channel & 1];
}

STDMETHODIMP_(LONG)
CAdapter::GetVolume(
    ULONG Node,
    ULONG Channel
    )
{
    return m_Volume[Node == NODE_MASTER_VOLUME ? 1 : 0][Channel & 1];
}

STDMETHODIMP_(void)
CAdapter::SetVolume(
    ULONG Node,
    ULONG Channel,
    LONG Level
    )
{
    if (Level > VOLUME_MAXIMUM) {
        Level = VOLUME_MAXIMUM;

    } else if (Level < VOLUME_MINIMUM) {
        Level = VOLUME_MINIMUM;
    }

    m_Volume[Node == NODE_MASTER_VOLUME ? 1 : 0][Channel & 1] = Level;
    Apply();
}

STDMETHODIMP_(BOOL)
CAdapter::GetMute(
    ULONG Node
    )
{
    return m_Mute[Node == NODE_MASTER_MUTE ? 1 : 0];
}

STDMETHODIMP_(void)
CAdapter::SetMute(
    ULONG Node,
    BOOL Mute
    )
{
    m_Mute[Node == NODE_MASTER_MUTE ? 1 : 0] = Mute ? TRUE : FALSE;
    Apply();
}

//
// The topology filter: the wave output comes in at a pin, passes its volume
// and mute and those of the whole, and leaves at the pin of the speakers.
//

static NTSTATUS PropertyVolume(PPCPROPERTY_REQUEST Request);
static NTSTATUS PropertyMute(PPCPROPERTY_REQUEST Request);
static NTSTATUS PropertyCpuResources(PPCPROPERTY_REQUEST Request);

static KSDATARANGE BridgeDataRange = {
    sizeof(KSDATARANGE),
    0,
    0,
    0,
    STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),
    STATICGUIDOF(KSDATAFORMAT_SUBTYPE_ANALOG),
    STATICGUIDOF(KSDATAFORMAT_SPECIFIER_NONE)
};

static PKSDATARANGE BridgeDataRanges[] = {
    &BridgeDataRange
};

static PCPIN_DESCRIPTOR TopologyPins[] = {
    {
        0, 0, 0,
        NULL,
        {
            0, NULL,
            0, NULL,
            SIZEOF_ARRAY(BridgeDataRanges), BridgeDataRanges,
            KSPIN_DATAFLOW_IN,
            KSPIN_COMMUNICATION_NONE,
            &KSNODETYPE_LEGACY_AUDIO_CONNECTOR,
            NULL,
            0
        }
    },
    {
        0, 0, 0,
        NULL,
        {
            0, NULL,
            0, NULL,
            SIZEOF_ARRAY(BridgeDataRanges), BridgeDataRanges,
            KSPIN_DATAFLOW_OUT,
            KSPIN_COMMUNICATION_NONE,
            &KSNODETYPE_SPEAKER,
            &KSAUDFNAME_VOLUME_CONTROL,
            0
        }
    }
};

static PCPROPERTY_ITEM VolumeProperties[] = {
    {
        &KSPROPSETID_Audio,
        KSPROPERTY_AUDIO_VOLUMELEVEL,
        KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_SET | KSPROPERTY_TYPE_BASICSUPPORT,
        PropertyVolume
    },
    {
        &KSPROPSETID_Audio,
        KSPROPERTY_AUDIO_CPU_RESOURCES,
        KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_BASICSUPPORT,
        PropertyCpuResources
    }
};

DEFINE_PCAUTOMATION_TABLE_PROP(VolumeAutomation, VolumeProperties);

static PCPROPERTY_ITEM MuteProperties[] = {
    {
        &KSPROPSETID_Audio,
        KSPROPERTY_AUDIO_MUTE,
        KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_SET | KSPROPERTY_TYPE_BASICSUPPORT,
        PropertyMute
    },
    {
        &KSPROPSETID_Audio,
        KSPROPERTY_AUDIO_CPU_RESOURCES,
        KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_BASICSUPPORT,
        PropertyCpuResources
    }
};

DEFINE_PCAUTOMATION_TABLE_PROP(MuteAutomation, MuteProperties);

static PCNODE_DESCRIPTOR TopologyNodes[NODE_COUNT] = {
    { 0, &VolumeAutomation, &KSNODETYPE_VOLUME, &KSAUDFNAME_WAVE_VOLUME },
    { 0, &MuteAutomation, &KSNODETYPE_MUTE, &KSAUDFNAME_WAVE_MUTE },
    { 0, &VolumeAutomation, &KSNODETYPE_VOLUME, &KSAUDFNAME_MASTER_VOLUME },
    { 0, &MuteAutomation, &KSNODETYPE_MUTE, &KSAUDFNAME_MASTER_MUTE }
};

static PCCONNECTION_DESCRIPTOR TopologyConnections[] = {
    { PCFILTER_NODE, TOPOLOGY_PIN_WAVE, NODE_WAVE_VOLUME, 1 },
    { NODE_WAVE_VOLUME, 0, NODE_WAVE_MUTE, 1 },
    { NODE_WAVE_MUTE, 0, NODE_MASTER_VOLUME, 1 },
    { NODE_MASTER_VOLUME, 0, NODE_MASTER_MUTE, 1 },
    { NODE_MASTER_MUTE, 0, PCFILTER_NODE, TOPOLOGY_PIN_OUTPUT }
};

static GUID TopologyCategories[] = {
    STATICGUIDOF(KSCATEGORY_AUDIO),
    STATICGUIDOF(KSCATEGORY_TOPOLOGY)
};

static PCFILTER_DESCRIPTOR TopologyDescriptor = {
    0,
    NULL,
    sizeof(PCPIN_DESCRIPTOR),
    SIZEOF_ARRAY(TopologyPins),
    TopologyPins,
    sizeof(PCNODE_DESCRIPTOR),
    SIZEOF_ARRAY(TopologyNodes),
    TopologyNodes,
    SIZEOF_ARRAY(TopologyConnections),
    TopologyConnections,
    SIZEOF_ARRAY(TopologyCategories),
    TopologyCategories
};

class CTopology : public IMiniportTopology, public CUnknown
{
public:
    PHDAADAPTER m_Adapter;

    DECLARE_STD_UNKNOWN();
    DEFINE_STD_CONSTRUCTOR(CTopology);
    ~CTopology();

    IMP_IMiniportTopology;
};

STDMETHODIMP
CTopology::NonDelegatingQueryInterface(
    REFIID Interface,
    PVOID *Object
    )
{
    if (IsEqualGUIDAligned(Interface, IID_IUnknown)) {
        *Object = PVOID(PUNKNOWN(PMINIPORTTOPOLOGY(this)));

    } else if (IsEqualGUIDAligned(Interface, IID_IMiniport)) {
        *Object = PVOID(PMINIPORT(PMINIPORTTOPOLOGY(this)));

    } else if (IsEqualGUIDAligned(Interface, IID_IMiniportTopology)) {
        *Object = PVOID(PMINIPORTTOPOLOGY(this));

    } else {
        *Object = NULL;
        return STATUS_INVALID_PARAMETER;
    }

    PUNKNOWN(*Object)->AddRef();
    return STATUS_SUCCESS;
}

CTopology::~CTopology()
{
    if (m_Adapter != NULL) {
        m_Adapter->Release();
    }
}

STDMETHODIMP_(NTSTATUS)
CTopology::Init(
    PUNKNOWN UnknownAdapter,
    PRESOURCELIST ResourceList,
    PPORTTOPOLOGY Port
    )
{
    return UnknownAdapter->QueryInterface(IID_IHdaAdapter, (PVOID *)&m_Adapter);
}

STDMETHODIMP_(NTSTATUS)
CTopology::GetDescription(
    PPCFILTER_DESCRIPTOR *Description
    )
{
    *Description = &TopologyDescriptor;
    return STATUS_SUCCESS;
}

STDMETHODIMP_(NTSTATUS)
CTopology::DataRangeIntersection(
    ULONG PinId,
    PKSDATARANGE DataRange,
    PKSDATARANGE MatchingDataRange,
    ULONG OutputBufferLength,
    PVOID ResultantFormat,
    PULONG ResultantFormatLength
    )
{
    return STATUS_NOT_IMPLEMENTED;
}

static NTSTATUS
CreateTopology(
    PUNKNOWN *Unknown,
    REFCLSID ClassId,
    PUNKNOWN UnknownOuter,
    POOL_TYPE PoolType
    )
{
    STD_CREATE_BODY_(CTopology, Unknown, UnknownOuter, PoolType, PMINIPORTTOPOLOGY);
}

//
// The properties of the nodes.
//

static NTSTATUS
BasicSupport(
    PPCPROPERTY_REQUEST Request,
    ULONG Access,
    ULONG Type,
    BOOLEAN Range
    )

/*++

Routine Description:

    This routine answers a request for the basic support of a property: the
    access alone (a ULONG), or the description, with the range of the volumes
    for a volume.

Arguments:

    Request - Supplies the request.

    Access - Supplies the access the property has.

    Type - Supplies the type of its value (VT_I4, VT_BOOL), or VT_ILLEGAL for none.

    Range - Supplies whether the range of the volumes follows.

Return Value:

    The status.

--*/

{
    ULONG Full = sizeof(KSPROPERTY_DESCRIPTION);
    PKSPROPERTY_DESCRIPTION Description;
    PKSPROPERTY_MEMBERSHEADER Members;
    PKSPROPERTY_STEPPING_LONG Stepping;

    if (Range) {
        Full += sizeof(KSPROPERTY_MEMBERSHEADER) + sizeof(KSPROPERTY_STEPPING_LONG);
    }

    if (Request->ValueSize >= sizeof(KSPROPERTY_DESCRIPTION) && Type != VT_ILLEGAL) {
        Description = PKSPROPERTY_DESCRIPTION(Request->Value);
        Description->AccessFlags = Access;
        Description->DescriptionSize = Full;
        Description->PropTypeSet.Set = KSPROPTYPESETID_General;
        Description->PropTypeSet.Id = Type;
        Description->PropTypeSet.Flags = 0;
        Description->MembersListCount = Range ? 1 : 0;
        Description->Reserved = 0;
        if (Range && Request->ValueSize >= Full) {
            Members = PKSPROPERTY_MEMBERSHEADER(Description + 1);
            Members->MembersFlags = KSPROPERTY_MEMBER_STEPPEDRANGES;
            Members->MembersSize = sizeof(KSPROPERTY_STEPPING_LONG);
            Members->MembersCount = 1;
            Members->Flags = 0;
            Stepping = PKSPROPERTY_STEPPING_LONG(Members + 1);
            Stepping->Bounds.SignedMaximum = VOLUME_MAXIMUM;
            Stepping->Bounds.SignedMinimum = VOLUME_MINIMUM;
            Stepping->SteppingDelta = VOLUME_STEP;
            Stepping->Reserved = 0;
            Request->ValueSize = Full;

        } else {
            Request->ValueSize = sizeof(KSPROPERTY_DESCRIPTION);
        }

        return STATUS_SUCCESS;
    }

    if (Request->ValueSize >= sizeof(ULONG)) {
        *PULONG(Request->Value) = Access;
        Request->ValueSize = sizeof(ULONG);
        return STATUS_SUCCESS;
    }

    if (Request->ValueSize == 0) {
        Request->ValueSize = Full;
        return STATUS_BUFFER_OVERFLOW;
    }

    Request->ValueSize = 0;
    return STATUS_BUFFER_TOO_SMALL;
}

static NTSTATUS
CheckValue(
    PPCPROPERTY_REQUEST Request,
    ULONG Size
    )
{
    if (Request->ValueSize == 0) {
        Request->ValueSize = Size;
        return STATUS_BUFFER_OVERFLOW;
    }

    if (Request->ValueSize < Size) {
        Request->ValueSize = 0;
        return STATUS_BUFFER_TOO_SMALL;
    }

    return STATUS_SUCCESS;
}

static NTSTATUS
PropertyVolume(
    PPCPROPERTY_REQUEST Request
    )
{
    PHDAADAPTER Adapter = ((CTopology *)PMINIPORTTOPOLOGY(Request->MajorTarget))->m_Adapter;
    NTSTATUS Status;
    LONG Channel;

    if (Request->Node != NODE_WAVE_VOLUME && Request->Node != NODE_MASTER_VOLUME) {
        return STATUS_INVALID_PARAMETER;
    }

    if (Request->Verb & KSPROPERTY_TYPE_BASICSUPPORT) {
        return BasicSupport(Request, KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_SET | KSPROPERTY_TYPE_BASICSUPPORT,
                            VT_I4, TRUE);
    }

    if (Request->InstanceSize < sizeof(LONG)) {
        return STATUS_INVALID_PARAMETER;
    }

    Channel = *PLONG(Request->Instance);
    if (Channel != CHANNEL_LEFT && Channel != CHANNEL_RIGHT && Channel != -1) {
        return STATUS_INVALID_PARAMETER;
    }

    Status = CheckValue(Request, sizeof(LONG));
    if (!NT_SUCCESS(Status) || Status == STATUS_BUFFER_OVERFLOW) {
        return Status;
    }

    if (Request->Verb & KSPROPERTY_TYPE_GET) {
        *PLONG(Request->Value) = Adapter->GetVolume(Request->Node, Channel == -1 ? CHANNEL_LEFT : Channel);
        Request->ValueSize = sizeof(LONG);
        return STATUS_SUCCESS;
    }

    if (Request->Verb & KSPROPERTY_TYPE_SET) {
        if (Channel == -1) {
            Adapter->SetVolume(Request->Node, CHANNEL_LEFT, *PLONG(Request->Value));
            Adapter->SetVolume(Request->Node, CHANNEL_RIGHT, *PLONG(Request->Value));

        } else {
            Adapter->SetVolume(Request->Node, Channel, *PLONG(Request->Value));
        }

        return STATUS_SUCCESS;
    }

    return STATUS_INVALID_DEVICE_REQUEST;
}

static NTSTATUS
PropertyMute(
    PPCPROPERTY_REQUEST Request
    )
{
    PHDAADAPTER Adapter = ((CTopology *)PMINIPORTTOPOLOGY(Request->MajorTarget))->m_Adapter;
    NTSTATUS Status;

    if (Request->Node != NODE_WAVE_MUTE && Request->Node != NODE_MASTER_MUTE) {
        return STATUS_INVALID_PARAMETER;
    }

    if (Request->Verb & KSPROPERTY_TYPE_BASICSUPPORT) {
        return BasicSupport(Request, KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_SET | KSPROPERTY_TYPE_BASICSUPPORT,
                            VT_BOOL, FALSE);
    }

    if (Request->InstanceSize < sizeof(LONG)) {
        return STATUS_INVALID_PARAMETER;
    }

    Status = CheckValue(Request, sizeof(BOOL));
    if (!NT_SUCCESS(Status) || Status == STATUS_BUFFER_OVERFLOW) {
        return Status;
    }

    if (Request->Verb & KSPROPERTY_TYPE_GET) {
        *(BOOL *)Request->Value = Adapter->GetMute(Request->Node);
        Request->ValueSize = sizeof(BOOL);
        return STATUS_SUCCESS;
    }

    if (Request->Verb & KSPROPERTY_TYPE_SET) {
        Adapter->SetMute(Request->Node, *(BOOL *)Request->Value);
        return STATUS_SUCCESS;
    }

    return STATUS_INVALID_DEVICE_REQUEST;
}

static NTSTATUS
PropertyCpuResources(
    PPCPROPERTY_REQUEST Request
    )
{
    NTSTATUS Status;

    if (Request->Verb & KSPROPERTY_TYPE_BASICSUPPORT) {
        return BasicSupport(Request, KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_BASICSUPPORT, VT_ILLEGAL, FALSE);
    }

    if (Request->Verb & KSPROPERTY_TYPE_GET) {
        Status = CheckValue(Request, sizeof(LONG));
        if (!NT_SUCCESS(Status) || Status == STATUS_BUFFER_OVERFLOW) {
            return Status;
        }

        //
        // The gains are applied by the processor, as the buffer is filled.
        //

        *PLONG(Request->Value) = KSAUDIO_CPU_RESOURCES_HOST_CPU;
        Request->ValueSize = sizeof(LONG);
        return STATUS_SUCCESS;
    }

    return STATUS_INVALID_DEVICE_REQUEST;
}

//
// The wave filter: a render pin of one stream, a DAC, and the bridge pin
// that is connected to the topology.
//

static KSDATARANGE_AUDIO WaveDataRange = {
    {
        sizeof(KSDATARANGE_AUDIO),
        0,
        0,
        0,
        STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),
        STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM),
        STATICGUIDOF(KSDATAFORMAT_SPECIFIER_WAVEFORMATEX)
    },
    WAVE_CHANNELS,
    WAVE_BITS,
    WAVE_BITS,
    WAVE_RATE,
    WAVE_RATE
};

static PKSDATARANGE WaveDataRanges[] = {
    PKSDATARANGE(&WaveDataRange)
};

static PCPIN_DESCRIPTOR WavePins[] = {
    {
        1, 1, 0,
        NULL,
        {
            0, NULL,
            0, NULL,
            SIZEOF_ARRAY(WaveDataRanges), WaveDataRanges,
            KSPIN_DATAFLOW_IN,
            KSPIN_COMMUNICATION_SINK,
            &KSCATEGORY_AUDIO,
            NULL,
            0
        }
    },
    {
        0, 0, 0,
        NULL,
        {
            0, NULL,
            0, NULL,
            SIZEOF_ARRAY(BridgeDataRanges), BridgeDataRanges,
            KSPIN_DATAFLOW_OUT,
            KSPIN_COMMUNICATION_NONE,
            &KSCATEGORY_AUDIO,
            NULL,
            0
        }
    }
};

static PCNODE_DESCRIPTOR WaveNodes[] = {
    { 0, NULL, &KSNODETYPE_DAC, NULL }
};

static PCCONNECTION_DESCRIPTOR WaveConnections[] = {
    { PCFILTER_NODE, WAVE_PIN_RENDER, 0, 1 },
    { 0, 0, PCFILTER_NODE, WAVE_PIN_BRIDGE }
};

static GUID WaveCategories[] = {
    STATICGUIDOF(KSCATEGORY_AUDIO),
    STATICGUIDOF(KSCATEGORY_RENDER)
};

static PCFILTER_DESCRIPTOR WaveDescriptor = {
    0,
    NULL,
    sizeof(PCPIN_DESCRIPTOR),
    SIZEOF_ARRAY(WavePins),
    WavePins,
    sizeof(PCNODE_DESCRIPTOR),
    SIZEOF_ARRAY(WaveNodes),
    WaveNodes,
    SIZEOF_ARRAY(WaveConnections),
    WaveConnections,
    SIZEOF_ARRAY(WaveCategories),
    WaveCategories
};

class CWave : public IMiniportWaveCyclic, public CUnknown
{
public:
    PHDAADAPTER m_Adapter;
    PPORTWAVECYCLIC m_Port;
    PSERVICEGROUP m_ServiceGroup;
    LONG m_StreamOpen;

    DECLARE_STD_UNKNOWN();
    DEFINE_STD_CONSTRUCTOR(CWave);
    ~CWave();

    IMP_IMiniportWaveCyclic;
};

//
// The stream: the buffer of the controller's stream, which the port fills
// as the buffer of a DMA channel (the stream is that channel, with no
// adapter object). The volumes are applied as it is filled.
//

class CStream : public IMiniportWaveCyclicStream, public IDmaChannel, public CUnknown
{
private:
    CWave *m_Wave;
    PHDAADAPTER m_Adapter;
    PUCHAR m_Buffer;
    KSSTATE m_State;

public:
    DECLARE_STD_UNKNOWN();
    DEFINE_STD_CONSTRUCTOR(CStream);
    ~CStream();

    NTSTATUS Init(CWave *Wave);

    IMP_IMiniportWaveCyclicStream;
    IMP_IDmaChannel;
};

static VOID
WaveNotify(
    PVOID Context
    )
{
    CWave *Wave = (CWave *)Context;

    //
    // From the interrupt of the controller or from its timer: the service
    // of the port is queued.
    //

    Wave->m_Port->Notify(Wave->m_ServiceGroup);
}

STDMETHODIMP
CWave::NonDelegatingQueryInterface(
    REFIID Interface,
    PVOID *Object
    )
{
    if (IsEqualGUIDAligned(Interface, IID_IUnknown)) {
        *Object = PVOID(PUNKNOWN(PMINIPORTWAVECYCLIC(this)));

    } else if (IsEqualGUIDAligned(Interface, IID_IMiniport)) {
        *Object = PVOID(PMINIPORT(PMINIPORTWAVECYCLIC(this)));

    } else if (IsEqualGUIDAligned(Interface, IID_IMiniportWaveCyclic)) {
        *Object = PVOID(PMINIPORTWAVECYCLIC(this));

    } else {
        *Object = NULL;
        return STATUS_INVALID_PARAMETER;
    }

    PUNKNOWN(*Object)->AddRef();
    return STATUS_SUCCESS;
}

CWave::~CWave()
{
    if (m_Adapter != NULL) {
        m_Adapter->StreamRun(FALSE);
        m_Adapter->SetNotify(NULL, NULL);
    }

    if (m_ServiceGroup != NULL) {
        m_ServiceGroup->Release();
    }

    if (m_Port != NULL) {
        m_Port->Release();
    }

    if (m_Adapter != NULL) {
        m_Adapter->Release();
    }
}

STDMETHODIMP_(NTSTATUS)
CWave::Init(
    PUNKNOWN UnknownAdapter,
    PRESOURCELIST ResourceList,
    PPORTWAVECYCLIC Port
    )
{
    NTSTATUS Status;

    Status = UnknownAdapter->QueryInterface(IID_IHdaAdapter, (PVOID *)&m_Adapter);
    if (!NT_SUCCESS(Status)) {
        m_Adapter = NULL;
        return Status;
    }

    Status = PcNewServiceGroup(&m_ServiceGroup, NULL);
    if (!NT_SUCCESS(Status)) {
        m_ServiceGroup = NULL;
        return Status;
    }

    m_Port = Port;
    m_Port->AddRef();
    m_Adapter->SetNotify(WaveNotify, this);
    return STATUS_SUCCESS;
}

STDMETHODIMP_(NTSTATUS)
CWave::GetDescription(
    PPCFILTER_DESCRIPTOR *Description
    )
{
    *Description = &WaveDescriptor;
    return STATUS_SUCCESS;
}

STDMETHODIMP_(NTSTATUS)
CWave::DataRangeIntersection(
    ULONG PinId,
    PKSDATARANGE DataRange,
    PKSDATARANGE MatchingDataRange,
    ULONG OutputBufferLength,
    PVOID ResultantFormat,
    PULONG ResultantFormatLength
    )
{
    //
    // The port's own intersection: the one format of the range.
    //

    return STATUS_NOT_IMPLEMENTED;
}

static BOOLEAN
FormatIsOurs(
    PKSDATAFORMAT DataFormat
    )
{
    PWAVEFORMATEX Format;

    if (DataFormat->FormatSize < sizeof(KSDATAFORMAT_WAVEFORMATEX) ||
        !IsEqualGUIDAligned(DataFormat->MajorFormat, KSDATAFORMAT_TYPE_AUDIO) ||
        !IsEqualGUIDAligned(DataFormat->Specifier, KSDATAFORMAT_SPECIFIER_WAVEFORMATEX)) {

        return FALSE;
    }

    Format = &PKSDATAFORMAT_WAVEFORMATEX(DataFormat)->WaveFormatEx;
    return Format->nChannels == WAVE_CHANNELS && Format->nSamplesPerSec == WAVE_RATE &&
           Format->wBitsPerSample == WAVE_BITS && Format->nBlockAlign == WAVE_FRAME_SIZE &&
           (Format->wFormatTag == WAVE_FORMAT_PCM || Format->wFormatTag == WAVE_FORMAT_EXTENSIBLE);
}

STDMETHODIMP_(NTSTATUS)
CWave::NewStream(
    PMINIPORTWAVECYCLICSTREAM *Stream,
    PUNKNOWN OuterUnknown,
    POOL_TYPE PoolType,
    ULONG Pin,
    BOOLEAN Capture,
    PKSDATAFORMAT DataFormat,
    PDMACHANNEL *DmaChannel,
    PSERVICEGROUP *ServiceGroup
    )
{
    CStream *New;
    NTSTATUS Status;

    if (Pin != WAVE_PIN_RENDER || Capture || !FormatIsOurs(DataFormat)) {
        return STATUS_INVALID_PARAMETER;
    }

    if (InterlockedCompareExchange(&m_StreamOpen, 1, 0) != 0) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    New = new(NonPagedPool, PIXPHDA_TAG) CStream(OuterUnknown);
    if (New == NULL) {
        InterlockedExchange(&m_StreamOpen, 0);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    New->AddRef();
    Status = New->Init(this);
    if (!NT_SUCCESS(Status)) {
        New->Release();
        return Status;
    }

    *Stream = PMINIPORTWAVECYCLICSTREAM(New);
    *DmaChannel = PDMACHANNEL(New);
    (*DmaChannel)->AddRef();
    *ServiceGroup = m_ServiceGroup;
    (*ServiceGroup)->AddRef();
    return STATUS_SUCCESS;
}

static NTSTATUS
CreateWave(
    PUNKNOWN *Unknown,
    REFCLSID ClassId,
    PUNKNOWN UnknownOuter,
    POOL_TYPE PoolType
    )
{
    STD_CREATE_BODY_(CWave, Unknown, UnknownOuter, PoolType, PMINIPORTWAVECYCLIC);
}

STDMETHODIMP
CStream::NonDelegatingQueryInterface(
    REFIID Interface,
    PVOID *Object
    )
{
    if (IsEqualGUIDAligned(Interface, IID_IUnknown)) {
        *Object = PVOID(PUNKNOWN(PMINIPORTWAVECYCLICSTREAM(this)));

    } else if (IsEqualGUIDAligned(Interface, IID_IMiniportWaveCyclicStream)) {
        *Object = PVOID(PMINIPORTWAVECYCLICSTREAM(this));

    } else if (IsEqualGUIDAligned(Interface, IID_IDmaChannel)) {
        *Object = PVOID(PDMACHANNEL(this));

    } else {
        *Object = NULL;
        return STATUS_INVALID_PARAMETER;
    }

    PUNKNOWN(*Object)->AddRef();
    return STATUS_SUCCESS;
}

CStream::~CStream()
{
    if (m_Wave != NULL) {
        m_Adapter->StreamRun(FALSE);
        InterlockedExchange(&m_Wave->m_StreamOpen, 0);
        m_Wave->Release();
    }
}

NTSTATUS
CStream::Init(
    CWave *Wave
    )
{
    m_Wave = Wave;
    m_Wave->AddRef();
    m_Adapter = Wave->m_Adapter;
    m_State = KSSTATE_STOP;
    m_Buffer = m_Adapter->Buffer();
    RtlZeroMemory(m_Buffer, WAVE_BUFFER_SIZE);
    m_Adapter->StreamProgram();
    return STATUS_SUCCESS;
}

STDMETHODIMP_(NTSTATUS)
CStream::SetFormat(
    PKSDATAFORMAT DataFormat
    )
{
    return FormatIsOurs(DataFormat) ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER;
}

STDMETHODIMP_(ULONG)
CStream::SetNotificationFreq(
    ULONG Interval,
    PULONG FrameSize
    )
{
    *FrameSize = WAVE_PART_SIZE;
    return WAVE_NOTIFY_MS;
}

STDMETHODIMP_(NTSTATUS)
CStream::SetState(
    KSSTATE State
    )
{
    switch (State) {
    case KSSTATE_RUN:
        m_Adapter->StreamRun(TRUE);
        break;

    case KSSTATE_STOP:

        //
        // Stopped, the stream starts again at the start of its buffer.
        //

        if (m_State != KSSTATE_STOP) {
            m_Adapter->StreamProgram();
        }

        break;

    default:
        m_Adapter->StreamRun(FALSE);
        break;
    }

    m_State = State;
    return STATUS_SUCCESS;
}

STDMETHODIMP_(NTSTATUS)
CStream::GetPosition(
    PULONG Position
    )
{
    *Position = m_Adapter->StreamPosition();
    return STATUS_SUCCESS;
}

STDMETHODIMP_(NTSTATUS)
CStream::NormalizePhysicalPosition(
    PLONGLONG PhysicalPosition
    )
{
    *PhysicalPosition = *PhysicalPosition * 10000000 / (WAVE_RATE * WAVE_FRAME_SIZE);
    return STATUS_SUCCESS;
}

STDMETHODIMP_(void)
CStream::Silence(
    PVOID Buffer,
    ULONG ByteCount
    )
{
    RtlZeroMemory(Buffer, ByteCount);
}

STDMETHODIMP_(NTSTATUS)
CStream::AllocateBuffer(
    ULONG BufferSize,
    PPHYSICAL_ADDRESS PhysicalAddressConstraint
    )
{
    //
    // The buffer is the controller's, of the one size.
    //

    return STATUS_SUCCESS;
}

STDMETHODIMP_(void)
CStream::FreeBuffer(
    void
    )
{
}

STDMETHODIMP_(ULONG)
CStream::TransferCount(
    void
    )
{
    return WAVE_BUFFER_SIZE;
}

STDMETHODIMP_(ULONG)
CStream::MaximumBufferSize(
    void
    )
{
    return WAVE_BUFFER_SIZE;
}

STDMETHODIMP_(ULONG)
CStream::AllocatedBufferSize(
    void
    )
{
    return WAVE_BUFFER_SIZE;
}

STDMETHODIMP_(ULONG)
CStream::BufferSize(
    void
    )
{
    return WAVE_BUFFER_SIZE;
}

STDMETHODIMP_(void)
CStream::SetBufferSize(
    ULONG BufferSize
    )
{
    //
    // The controller plays the whole buffer: its size stays.
    //
}

STDMETHODIMP_(PVOID)
CStream::SystemAddress(
    void
    )
{
    return m_Buffer;
}

STDMETHODIMP_(PHYSICAL_ADDRESS)
CStream::PhysicalAddress(
    void
    )
{
    return m_Adapter->BufferPhysical();
}

STDMETHODIMP_(PADAPTER_OBJECT)
CStream::GetAdapterObject(
    void
    )
{
    return NULL;
}

STDMETHODIMP_(void)
CStream::CopyTo(
    PVOID Destination,
    PVOID Source,
    ULONG ByteCount
    )

/*++

Routine Description:

    This routine copies what the port plays into the buffer, with the gains
    of the volumes applied to its samples.

Arguments:

    Destination - Supplies where in the buffer.

    Source - Supplies the samples.

    ByteCount - Supplies their size.

--*/

{
    ULONG Gain[2];
    ULONG Offset = (ULONG)((PUCHAR)Destination - m_Buffer);
    SHORT UNALIGNED *From = (SHORT UNALIGNED *)Source;
    PSHORT To = (PSHORT)Destination;
    ULONG Channel;
    ULONG Count;

    Gain[0] = m_Adapter->Gain(CHANNEL_LEFT);
    Gain[1] = m_Adapter->Gain(CHANNEL_RIGHT);
    if ((Gain[0] == 0x10000 && Gain[1] == 0x10000) || (Offset & 1) != 0 || (ByteCount & 1) != 0) {
        RtlCopyMemory(Destination, Source, ByteCount);
        return;
    }

    Channel = (Offset / 2) & 1;
    for (Count = ByteCount / 2; Count != 0; Count -= 1) {
        *To = (SHORT)(((LONG)*From * (LONG)Gain[Channel]) >> 16);
        To += 1;
        From += 1;
        Channel ^= 1;
    }
}

STDMETHODIMP_(void)
CStream::CopyFrom(
    PVOID Destination,
    PVOID Source,
    ULONG ByteCount
    )
{
    RtlCopyMemory(Destination, Source, ByteCount);
}

//
// The adapter driver.
//

static NTSTATUS
InstallSubdevice(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp,
    PWCHAR Name,
    REFGUID PortClassId,
    PFNCREATEINSTANCE Create,
    PUNKNOWN UnknownAdapter,
    PUNKNOWN *UnknownPort
    )

/*++

Routine Description:

    This routine makes a port and a miniport, binds them and registers them
    as a subdevice (a filter) of the device.

Arguments:

    DeviceObject, Irp - Supply the device and the request that starts it.

    Name - Supplies the name of the subdevice, which the INF gives its
        device interfaces by.

    PortClassId - Supplies the class of the port.

    Create - Supplies the routine that makes the miniport.

    UnknownAdapter - Supplies the adapter, which the miniport is given.

    UnknownPort - Receives the port, for the connection of the two.

Return Value:

    The status.

--*/

{
    PPORT Port;
    PUNKNOWN Miniport;
    NTSTATUS Status;

    *UnknownPort = NULL;
    Status = PcNewPort(&Port, PortClassId);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    Status = Create(&Miniport, GUID_NULL, NULL, NonPagedPool);
    if (NT_SUCCESS(Status)) {
        Status = Port->Init(DeviceObject, Irp, Miniport, UnknownAdapter, NULL);
        if (NT_SUCCESS(Status)) {
            Status = PcRegisterSubdevice(DeviceObject, Name, Port);
        }

        Miniport->Release();
    }

    if (NT_SUCCESS(Status)) {
        Status = Port->QueryInterface(IID_IUnknown, (PVOID *)UnknownPort);
    }

    Port->Release();
    return Status;
}

static NTSTATUS
StartDevice(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp,
    PRESOURCELIST ResourceList
    )
{
    CAdapter *Adapter;
    PUNKNOWN UnknownAdapter;
    PUNKNOWN Topology = NULL;
    PUNKNOWN Wave = NULL;
    NTSTATUS Status;

    if (StatePath != NULL) {
        RtlCreateRegistryKey(RTL_REGISTRY_ABSOLUTE, StatePath);
    }

    Adapter = new(NonPagedPool, PIXPHDA_TAG) CAdapter(NULL);
    if (Adapter == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Adapter->AddRef();
    Status = Adapter->Init(ResourceList);
    UnknownAdapter = PUNKNOWN(PHDAADAPTER(Adapter));
    if (NT_SUCCESS(Status)) {
        Status = InstallSubdevice(DeviceObject, Irp, L"Topology", CLSID_PortTopology, CreateTopology, UnknownAdapter,
                                  &Topology);
    }

    if (NT_SUCCESS(Status)) {
        Status = InstallSubdevice(DeviceObject, Irp, L"Wave", CLSID_PortWaveCyclic, CreateWave, UnknownAdapter,
                                  &Wave);
    }

    if (NT_SUCCESS(Status)) {
        Status = PcRegisterPhysicalConnection(DeviceObject, Wave, WAVE_PIN_BRIDGE, Topology, TOPOLOGY_PIN_WAVE);
    }

    if (Topology != NULL) {
        Topology->Release();
    }

    if (Wave != NULL) {
        Wave->Release();
    }

    //
    // The miniports keep the adapter, and with the last of them the
    // controller stops.
    //

    StateNumber(L"StartStatus", Status);
    Adapter->Release();
    return Status;
}

static NTSTATUS
AddDevice(
    PDRIVER_OBJECT DriverObject,
    PDEVICE_OBJECT PhysicalDeviceObject
    )
{
    return PcAddAdapterDevice(DriverObject, PhysicalDeviceObject, PCPFNSTARTDEVICE(StartDevice), 2, 0);
}

extern "C"
NTSTATUS
DriverEntry(
    PDRIVER_OBJECT DriverObject,
    PUNICODE_STRING RegistryPath
    )
{
    static const WCHAR State[] = L"\\State";

    StatePath = (PWSTR)ExAllocatePoolWithTag(PagedPool, RegistryPath->Length + sizeof(State), PIXPHDA_TAG);
    if (StatePath != NULL) {
        RtlCopyMemory(StatePath, RegistryPath->Buffer, RegistryPath->Length);
        RtlCopyMemory((PUCHAR)StatePath + RegistryPath->Length, State, sizeof(State));
    }

    return PcInitializeAdapterDriver(DriverObject, RegistryPath, PDRIVER_ADD_DEVICE(AddDevice));
}
