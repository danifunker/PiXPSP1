/*++

Module Name:

    bcmaudio.cpp

Abstract:

    The WDM audio driver of the Raspberry Pi: an adapter driver of PortCls for
    the audio controller the HAL enumerates (ARC\AudioController), with a
    wave filter (a miniport of the WaveCyclic port: one render stream, 48 kHz
    16-bit stereo, which the kernel's mixer feeds) and a topology filter (the
    volume and the mute of the wave output and of the whole). What plays is
    the output of drivers\bcmsound (HDMI, the jack, or nowhere), built into
    this driver as its engine: it reads the buffer of the stream as a DMA
    channel would, a half of its ring at a time, and tells the port.

    With this driver DirectSound has a kernel streaming device and does not
    emulate itself on the wave output (which cost half a second).

--*/

#include <initguid.h>
#include <stdunk.h>
#include <portcls.h>
#include <ksdebug.h>
#include "bcmaudio.h"

//
// The adapter: the engine, and the volumes and mutes of the topology, which
// make the gains of the wave output.
//

DEFINE_GUID(IID_IBcmAdapter, 0x7c1e9a52, 0x4b6d, 0x4f0e, 0x9a, 0x35, 0x1d, 0x52, 0x60, 0xc4, 0x8e, 0x71);

DECLARE_INTERFACE_(IBcmAdapter, IUnknown)
{
    DEFINE_ABSTRACT_UNKNOWN()

    STDMETHOD_(PGLOBAL_DEVICE_INFO, Engine)(THIS) PURE;
    STDMETHOD_(LONG, GetVolume)(THIS_ ULONG Node, ULONG Channel) PURE;
    STDMETHOD_(void, SetVolume)(THIS_ ULONG Node, ULONG Channel, LONG Level) PURE;
    STDMETHOD_(BOOL, GetMute)(THIS_ ULONG Node) PURE;
    STDMETHOD_(void, SetMute)(THIS_ ULONG Node, BOOL Mute) PURE;
};

typedef IBcmAdapter *PBCMADAPTER;

//
// The engine and the device, for the shutdown of the system (the output is
// stopped then, as the older driver stops it).
//

extern "C" {

//
// Of ntddk.h, which PortCls's headers do not include (they are on wdm.h).
//

NTKERNELAPI
NTSTATUS
IoRegisterShutdownNotification(
    IN PDEVICE_OBJECT DeviceObject
    );

NTKERNELAPI
VOID
IoUnregisterShutdownNotification(
    IN PDEVICE_OBJECT DeviceObject
    );

}

static PGLOBAL_DEVICE_INFO ShutdownEngine;
static PDEVICE_OBJECT ShutdownDevice;

class CAdapter : public IBcmAdapter, public CUnknown
{
private:
    PGLOBAL_DEVICE_INFO m_Engine;
    LONG m_Volume[2][2];                // wave and master; left and right
    BOOL m_Mute[2];

    void Apply(void);

public:
    DECLARE_STD_UNKNOWN();
    DEFINE_STD_CONSTRUCTOR(CAdapter);
    ~CAdapter();

    void Init(PGLOBAL_DEVICE_INFO Engine);

    STDMETHODIMP_(PGLOBAL_DEVICE_INFO) Engine(void);
    STDMETHODIMP_(LONG) GetVolume(ULONG Node, ULONG Channel);
    STDMETHODIMP_(void) SetVolume(ULONG Node, ULONG Channel, LONG Level);
    STDMETHODIMP_(BOOL) GetMute(ULONG Node);
    STDMETHODIMP_(void) SetMute(ULONG Node, BOOL Mute);
};

STDMETHODIMP
CAdapter::NonDelegatingQueryInterface(
    REFIID Interface,
    PVOID *Object
    )
{
    if (IsEqualGUIDAligned(Interface, IID_IUnknown)) {
        *Object = PVOID(PUNKNOWN(PBCMADAPTER(this)));

    } else if (IsEqualGUIDAligned(Interface, IID_IBcmAdapter)) {
        *Object = PVOID(PBCMADAPTER(this));

    } else {
        *Object = NULL;
        return STATUS_INVALID_PARAMETER;
    }

    PUNKNOWN(*Object)->AddRef();
    return STATUS_SUCCESS;
}

CAdapter::~CAdapter()
{
    if (m_Engine != NULL) {
        if (ShutdownEngine == m_Engine) {
            IoUnregisterShutdownNotification(ShutdownDevice);
            ShutdownEngine = NULL;
        }

        BcmSoundStop(m_Engine);
    }
}

void
CAdapter::Init(
    PGLOBAL_DEVICE_INFO Engine
    )
{
    m_Engine = Engine;
    Apply();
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
    ULONG Gain[2];
    ULONG Channel;
    LONG Level;
    ULONG Decibels;

    for (Channel = 0; Channel < 2; Channel += 1) {
        Gain[Channel] = 0;
        if (!m_Mute[0] && !m_Mute[1] && m_Volume[0][Channel] > VOLUME_MINIMUM &&
            m_Volume[1][Channel] > VOLUME_MINIMUM) {

            Level = m_Volume[0][Channel] + m_Volume[1][Channel];
            Decibels = (ULONG)(-Level + 0x8000) >> 16;
            Gain[Channel] = Table[Decibels % 6] >> (Decibels / 6);
        }
    }

    OutputWaveGain(m_Engine, Gain[0], Gain[1]);
}

STDMETHODIMP_(PGLOBAL_DEVICE_INFO)
CAdapter::Engine(
    void
    )
{
    return m_Engine;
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
    PBCMADAPTER m_Adapter;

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
    return UnknownAdapter->QueryInterface(IID_IBcmAdapter, (PVOID *)&m_Adapter);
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
    PBCMADAPTER Adapter = ((CTopology *)PMINIPORTTOPOLOGY(Request->MajorTarget))->m_Adapter;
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
    PBCMADAPTER Adapter = ((CTopology *)PMINIPORTTOPOLOGY(Request->MajorTarget))->m_Adapter;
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
        // The gains are applied by the processor, in the engine.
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
    PBCMADAPTER m_Adapter;
    PPORTWAVECYCLIC m_Port;
    PSERVICEGROUP m_ServiceGroup;
    LONG m_StreamOpen;

    DECLARE_STD_UNKNOWN();
    DEFINE_STD_CONSTRUCTOR(CWave);
    ~CWave();

    IMP_IMiniportWaveCyclic;
};

//
// The stream: the buffer the engine reads, which the port fills as the
// buffer of a DMA channel (the stream is that channel, with no adapter).
//

class CStream : public IMiniportWaveCyclicStream, public IDmaChannel, public CUnknown
{
private:
    CWave *m_Wave;
    PGLOBAL_DEVICE_INFO m_Engine;
    PUCHAR m_Buffer;
    ULONG m_AllocatedSize;
    ULONG m_BufferSize;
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
    // From the engine, with its lock: the service of the port is queued.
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
        OutputWaveNotify(m_Adapter->Engine(), NULL, NULL);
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

    Status = UnknownAdapter->QueryInterface(IID_IBcmAdapter, (PVOID *)&m_Adapter);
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
    OutputWaveNotify(m_Adapter->Engine(), WaveNotify, this);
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

    New = new(NonPagedPool, BCMAUDIO_TAG) CStream(OuterUnknown);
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
        OutputWaveSet(m_Engine, NULL, 0, 0, 0, 0);
        FreeBuffer();
        InterlockedExchange(&m_Wave->m_StreamOpen, 0);
        m_Wave->Release();
    }
}

NTSTATUS
CStream::Init(
    CWave *Wave
    )
{
    NTSTATUS Status;

    m_Wave = Wave;
    m_Wave->AddRef();
    m_Engine = Wave->m_Adapter->Engine();
    m_State = KSSTATE_STOP;
    Status = AllocateBuffer(WAVE_BUFFER_SIZE, NULL);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    OutputWaveSet(m_Engine, m_Buffer, m_BufferSize, WAVE_RATE, WAVE_BITS, WAVE_CHANNELS);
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
    *FrameSize = WAVE_RATE * WAVE_NOTIFY_MS / 1000 * WAVE_FRAME_SIZE;
    return WAVE_NOTIFY_MS;
}

STDMETHODIMP_(NTSTATUS)
CStream::SetState(
    KSSTATE State
    )
{
    switch (State) {
    case KSSTATE_RUN:
        if (!OutputWaveRun(m_Engine, TRUE)) {
            return STATUS_UNSUCCESSFUL;
        }

        break;

    case KSSTATE_STOP:

        //
        // Stopped, the stream starts again at the start of its buffer.
        //

        OutputWaveSet(m_Engine, m_Buffer, m_BufferSize, WAVE_RATE, WAVE_BITS, WAVE_CHANNELS);
        break;

    default:
        OutputWaveRun(m_Engine, FALSE);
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
    *Position = OutputWavePosition(m_Engine);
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
    if (m_Buffer != NULL) {
        return STATUS_UNSUCCESSFUL;
    }

    BufferSize -= BufferSize % WAVE_FRAME_SIZE;
    m_Buffer = (PUCHAR)ExAllocatePoolWithTag(NonPagedPool, BufferSize, BCMAUDIO_TAG);
    if (m_Buffer == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(m_Buffer, BufferSize);
    m_AllocatedSize = BufferSize;
    m_BufferSize = BufferSize;
    return STATUS_SUCCESS;
}

STDMETHODIMP_(void)
CStream::FreeBuffer(
    void
    )
{
    if (m_Buffer != NULL) {
        ExFreePool(m_Buffer);
        m_Buffer = NULL;
        m_AllocatedSize = 0;
        m_BufferSize = 0;
    }
}

STDMETHODIMP_(ULONG)
CStream::TransferCount(
    void
    )
{
    return m_BufferSize;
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
    return m_AllocatedSize;
}

STDMETHODIMP_(ULONG)
CStream::BufferSize(
    void
    )
{
    return m_BufferSize;
}

STDMETHODIMP_(void)
CStream::SetBufferSize(
    ULONG BufferSize
    )
{
    //
    // The engine reads the whole buffer: its size stays.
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
    PHYSICAL_ADDRESS Address;

    Address.QuadPart = 0;
    return Address;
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
{
    RtlCopyMemory(Destination, Source, ByteCount);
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

static UNICODE_STRING ServicePath;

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
    PGLOBAL_DEVICE_INFO Engine;
    CAdapter *Adapter;
    PUNKNOWN UnknownAdapter;
    PUNKNOWN Topology = NULL;
    PUNKNOWN Wave = NULL;
    NTSTATUS Status;

    //
    // The hardware is what the firmware described (the device has no
    // resources of Plug and Play): the engine finds it.
    //

    Status = BcmSoundStart(&ServicePath, &Engine);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    Adapter = new(NonPagedPool, BCMAUDIO_TAG) CAdapter(NULL);
    if (Adapter == NULL) {
        BcmSoundStop(Engine);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Adapter->AddRef();
    Adapter->Init(Engine);
    if (ShutdownEngine == NULL && NT_SUCCESS(IoRegisterShutdownNotification(DeviceObject))) {
        ShutdownDevice = DeviceObject;
        ShutdownEngine = Engine;
    }

    UnknownAdapter = PUNKNOWN(PBCMADAPTER(Adapter));
    Status = InstallSubdevice(DeviceObject, Irp, L"Topology", CLSID_PortTopology, CreateTopology, UnknownAdapter,
                              &Topology);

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
    // The miniports keep the adapter, and with the last of them the engine
    // stops.
    //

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

static NTSTATUS
Shutdown(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp
    )
{
    if (ShutdownEngine != NULL) {
        OutputShutdown(ShutdownEngine);
    }

    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

extern "C"
NTSTATUS
DriverEntry(
    PDRIVER_OBJECT DriverObject,
    PUNICODE_STRING RegistryPath
    )
{
    NTSTATUS Status;

    ServicePath.Buffer = (PWSTR)ExAllocatePoolWithTag(PagedPool, RegistryPath->Length + sizeof(WCHAR), BCMAUDIO_TAG);
    if (ServicePath.Buffer == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlCopyMemory(ServicePath.Buffer, RegistryPath->Buffer, RegistryPath->Length);
    ServicePath.Buffer[RegistryPath->Length / sizeof(WCHAR)] = 0;
    ServicePath.Length = RegistryPath->Length;
    ServicePath.MaximumLength = RegistryPath->Length + sizeof(WCHAR);
    Status = PcInitializeAdapterDriver(DriverObject, RegistryPath, PDRIVER_ADD_DEVICE(AddDevice));
    if (NT_SUCCESS(Status)) {

        //
        // PortCls has no use for the shutdown request: it is the driver's.
        //

        DriverObject->MajorFunction[IRP_MJ_SHUTDOWN] = Shutdown;
    }

    return Status;
}
