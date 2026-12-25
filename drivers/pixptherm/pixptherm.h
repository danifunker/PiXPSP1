/*++

Module Name:

    pixptherm.h

Abstract:

    What pixptherm.sys, the sensor driver of the port, gives a program: the
    temperatures of the board and the speed of its fan, read with one device
    control of \\.\PixpTherm. Shared by the driver, the performance DLL
    (pixpperf.dll) and the monitor (pixptemp.exe).

--*/

#ifndef _PIXPTHERM_
#define _PIXPTHERM_

#define PIXPTHERM_DEVICE_NAME       L"\\Device\\PixpTherm"
#define PIXPTHERM_LINK_NAME         L"\\DosDevices\\PixpTherm"
#define PIXPTHERM_WIN32_NAME        "\\\\.\\PixpTherm"

//
// IOCTL_PIXPTHERM_READ: no input; the output is a PIXPTHERM_READING with as
// many sensors as the board has (Count), each read at the call.
//

#define IOCTL_PIXPTHERM_READ        CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_READ_ACCESS)

#define PIXPTHERM_VERSION           1
#define PIXPTHERM_MAXIMUM_SENSORS   8
#define PIXPTHERM_NAME_LENGTH       32

//
// The kinds: a temperature in thousandths of a degree Celsius, a speed in
// revolutions a minute.
//

#define PIXPTHERM_TEMPERATURE       1
#define PIXPTHERM_FAN_SPEED         2

typedef struct _PIXPTHERM_SENSOR {
    ULONG Kind;
    ULONG Valid;                    // 0: the sensor gave no reading this time
    LONG Value;
    WCHAR Name[PIXPTHERM_NAME_LENGTH];
} PIXPTHERM_SENSOR, *PPIXPTHERM_SENSOR;

typedef struct _PIXPTHERM_READING {
    ULONG Version;
    ULONG Count;
    PIXPTHERM_SENSOR Sensor[PIXPTHERM_MAXIMUM_SENSORS];
} PIXPTHERM_READING, *PPIXPTHERM_READING;

#endif // _PIXPTHERM_
