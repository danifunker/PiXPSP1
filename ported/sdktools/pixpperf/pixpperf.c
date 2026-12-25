/*++

Module Name:

    pixpperf.c

Abstract:

    The performance counters of the sensor driver of the port
    (drivers\pixptherm): what Performance Monitor loads to show the object
    "Sensors", with an instance for each sensor of the board and two
    counters, the temperature in whole degrees Celsius and the speed of the
    fan in revolutions a minute.

    The library is named under the Performance key of the driver's service
    (Library, Open, Collect, Close); "lodctr pixpperf.ini" gives the object
    and its counters their indexes (First Counter and First Help of that
    key), which are read here when the library is opened. Each collection
    reads the sensors once, with the device control of pixptherm.h.

    The port's own.

--*/

#include <windows.h>
#include <winioctl.h>
#include <winperf.h>
#include <string.h>
#include "pixptherm.h"
#include "pixpperf.h"

#define QWORD_ROUND(Size)   (((Size) + 7) & ~7)

//
// What one collection returns: the object, its two counters, and for each
// sensor an instance, its name and its two values.
//

typedef struct _SENSOR_DEFINITION {
    PERF_OBJECT_TYPE Object;
    PERF_COUNTER_DEFINITION Temperature;
    PERF_COUNTER_DEFINITION FanSpeed;
} SENSOR_DEFINITION;

typedef struct _SENSOR_COUNTERS {
    PERF_COUNTER_BLOCK Block;
    DWORD Temperature;
    DWORD FanSpeed;
} SENSOR_COUNTERS;

#define INSTANCE_NAME_BYTES     QWORD_ROUND(PIXPTHERM_NAME_LENGTH * sizeof(WCHAR))
#define INSTANCE_BYTES          (sizeof(PERF_INSTANCE_DEFINITION) + INSTANCE_NAME_BYTES + QWORD_ROUND(sizeof(SENSOR_COUNTERS)))

static HANDLE Driver = INVALID_HANDLE_VALUE;
static DWORD FirstCounter;
static DWORD FirstHelp;
static LONG OpenCount;
static BOOL Ready;

DWORD APIENTRY
OpenSensorPerf (
    LPWSTR DeviceNames
    )
{
    HKEY Key;
    DWORD Size;
    DWORD Type;

    UNREFERENCED_PARAMETER(DeviceNames);

    if (OpenCount == 0) {
        Ready = FALSE;
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Services\\pixptherm\\Performance", 0,
                          KEY_READ, &Key) == ERROR_SUCCESS) {
            Size = sizeof(DWORD);
            if (RegQueryValueExA(Key, "First Counter", NULL, &Type, (LPBYTE)&FirstCounter, &Size) == ERROR_SUCCESS) {
                Size = sizeof(DWORD);
                if (RegQueryValueExA(Key, "First Help", NULL, &Type, (LPBYTE)&FirstHelp, &Size) == ERROR_SUCCESS) {
                    Ready = TRUE;
                }
            }

            RegCloseKey(Key);
        }

        Driver = CreateFileA(PIXPTHERM_WIN32_NAME, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                             OPEN_EXISTING, 0, NULL);
    }

    OpenCount += 1;
    return ERROR_SUCCESS;
}

static BOOL
Wanted (
    LPWSTR ValueName
    )

/*++

Routine Description:

    Whether a query asks for this object: "Global", or a list of object
    indexes that has ours. "Foreign" and "Costly" data there is none.

--*/

{
    DWORD Number;

    if (ValueName == NULL || *ValueName == 0 || !lstrcmpiW(ValueName, L"Global")) {
        return TRUE;
    }

    if (!_wcsnicmp(ValueName, L"Foreign", 7) || !lstrcmpiW(ValueName, L"Costly")) {
        return FALSE;
    }

    while (*ValueName != 0) {
        while (*ValueName == L' ') {
            ValueName += 1;
        }

        if (*ValueName < L'0' || *ValueName > L'9') {
            break;
        }

        Number = 0;
        while (*ValueName >= L'0' && *ValueName <= L'9') {
            Number = Number * 10 + (*ValueName - L'0');
            ValueName += 1;
        }

        if (Number == FirstCounter + SENSOR_OBJECT) {
            return TRUE;
        }
    }

    return FALSE;
}

static VOID
DefineCounter (
    PERF_COUNTER_DEFINITION *Counter,
    DWORD NameOffset,
    DWORD ValueOffset
    )
{
    ZeroMemory(Counter, sizeof(*Counter));
    Counter->ByteLength = sizeof(*Counter);
    Counter->CounterNameTitleIndex = FirstCounter + NameOffset;
    Counter->CounterHelpTitleIndex = FirstHelp + NameOffset;
    Counter->DefaultScale = 0;
    Counter->DetailLevel = PERF_DETAIL_NOVICE;
    Counter->CounterType = PERF_COUNTER_RAWCOUNT;
    Counter->CounterSize = sizeof(DWORD);
    Counter->CounterOffset = ValueOffset;
}

DWORD APIENTRY
CollectSensorPerf (
    LPWSTR ValueName,
    LPVOID *Data,
    LPDWORD TotalBytes,
    LPDWORD ObjectTypes
    )
{
    PIXPTHERM_READING Reading;
    SENSOR_DEFINITION *Definition;
    PBYTE Next;
    DWORD Returned;
    DWORD Needed;
    DWORD Index;

    if (!Ready || Driver == INVALID_HANDLE_VALUE || !Wanted(ValueName) ||
        !DeviceIoControl(Driver, IOCTL_PIXPTHERM_READ, NULL, 0, &Reading, sizeof(Reading), &Returned, NULL) ||
        Returned < sizeof(Reading) || Reading.Count == 0) {
        *TotalBytes = 0;
        *ObjectTypes = 0;
        return ERROR_SUCCESS;
    }

    if (Reading.Count > PIXPTHERM_MAXIMUM_SENSORS) {
        Reading.Count = PIXPTHERM_MAXIMUM_SENSORS;
    }

    Needed = sizeof(SENSOR_DEFINITION) + Reading.Count * INSTANCE_BYTES;
    if (*TotalBytes < Needed) {
        *TotalBytes = 0;
        *ObjectTypes = 0;
        return ERROR_MORE_DATA;
    }

    Definition = (SENSOR_DEFINITION *)*Data;
    ZeroMemory(Definition, sizeof(*Definition));
    Definition->Object.TotalByteLength = Needed;
    Definition->Object.DefinitionLength = sizeof(SENSOR_DEFINITION);
    Definition->Object.HeaderLength = sizeof(PERF_OBJECT_TYPE);
    Definition->Object.ObjectNameTitleIndex = FirstCounter + SENSOR_OBJECT;
    Definition->Object.ObjectHelpTitleIndex = FirstHelp + SENSOR_OBJECT;
    Definition->Object.DetailLevel = PERF_DETAIL_NOVICE;
    Definition->Object.NumCounters = 2;
    Definition->Object.DefaultCounter = 0;
    Definition->Object.NumInstances = (LONG)Reading.Count;
    Definition->Object.CodePage = 0;
    DefineCounter(&Definition->Temperature, SENSOR_TEMPERATURE, FIELD_OFFSET(SENSOR_COUNTERS, Temperature));
    DefineCounter(&Definition->FanSpeed, SENSOR_FAN_SPEED, FIELD_OFFSET(SENSOR_COUNTERS, FanSpeed));

    Next = (PBYTE)(Definition + 1);
    for (Index = 0; Index < Reading.Count; Index += 1) {
        PERF_INSTANCE_DEFINITION *Instance = (PERF_INSTANCE_DEFINITION *)Next;
        SENSOR_COUNTERS *Counters;
        PWCHAR Name;
        LONG Value = Reading.Sensor[Index].Valid ? Reading.Sensor[Index].Value : 0;

        ZeroMemory(Instance, INSTANCE_BYTES);
        Reading.Sensor[Index].Name[PIXPTHERM_NAME_LENGTH - 1] = 0;
        Instance->ByteLength = sizeof(PERF_INSTANCE_DEFINITION) + INSTANCE_NAME_BYTES;
        Instance->ParentObjectTitleIndex = 0;
        Instance->ParentObjectInstance = 0;
        Instance->UniqueID = PERF_NO_UNIQUE_ID;
        Instance->NameOffset = sizeof(PERF_INSTANCE_DEFINITION);
        Instance->NameLength = (lstrlenW(Reading.Sensor[Index].Name) + 1) * sizeof(WCHAR);
        Name = (PWCHAR)(Instance + 1);
        lstrcpyW(Name, Reading.Sensor[Index].Name);

        //
        // (a name of a counter instance may not hold the marks Performance
        // Monitor reads a path by)
        //

        for (; *Name != 0; Name += 1) {
            if (*Name == L'(' || *Name == L')' || *Name == L'/' || *Name == L'#' || *Name == L'\\') {
                *Name = (*Name == L'(') ? L'[' : (*Name == L')') ? L']' : L'-';
            }
        }

        Counters = (SENSOR_COUNTERS *)(Next + Instance->ByteLength);
        Counters->Block.ByteLength = QWORD_ROUND(sizeof(SENSOR_COUNTERS));
        if (Reading.Sensor[Index].Kind == PIXPTHERM_FAN_SPEED) {
            Counters->FanSpeed = (DWORD)(Value < 0 ? 0 : Value);
        } else {
            Counters->Temperature = (DWORD)(Value < 0 ? 0 : (Value + 500) / 1000);
        }

        Next += INSTANCE_BYTES;
    }

    *Data = Next;
    *TotalBytes = Needed;
    *ObjectTypes = 1;
    return ERROR_SUCCESS;
}

DWORD APIENTRY
CloseSensorPerf (
    VOID
    )
{
    if (OpenCount != 0) {
        OpenCount -= 1;
        if (OpenCount == 0 && Driver != INVALID_HANDLE_VALUE) {
            CloseHandle(Driver);
            Driver = INVALID_HANDLE_VALUE;
        }
    }

    return ERROR_SUCCESS;
}
